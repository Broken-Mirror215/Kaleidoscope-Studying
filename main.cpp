#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <cassert>
#include "llvm/IR/Value.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/IR/Verifier.h"
#include "llvm/IR/PassManager.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/IR/PassInstrumentation.h"
#include "llvm/Passes/StandardInstrumentations.h"
#include "llvm/Transforms/InstCombine/InstCombine.h"
#include "llvm/Transforms/Scalar/Reassociate.h"
#include "llvm/Transforms/Scalar/GVN.h"
#include "llvm/Transforms/Scalar/SimplifyCFG.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/ExecutionEngine/Orc/ThreadSafeModule.h"
#include "llvm/Support/Error.h"
#include "llvm/Transforms/Utils/Mem2Reg.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Target/TargetOptions.h"
#include <system_error>
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/DIBuilder.h"
#include "llvm/BinaryFormat/Dwarf.h"
#include "llvm/ADT/SmallVector.h"




//===----------------------------------------------------------------------===//
// Lexer
//===----------------------------------------------------------------------===//

// The lexer returns tokens [0-255] if it is an unknown character, otherwise one
// of these for known things.
enum Token {
  tok_eof = -1,

  // commands
  tok_def = -2,
  tok_extern = -3,

  // primary
  tok_identifier = -4,
  tok_number = -5,

  //if/then/else
  tok_if = -6,
  tok_then = -7,
  tok_else =-8,

  tok_for = -9,
  tok_in = -10,

  tok_binary = -11,
  tok_unary = -12,

  tok_var = -13
};

static std::string IdentifierStr; // Filled in if tok_identifier
static double NumVal;             // Filled in if tok_number
struct SourceLocation {
  int Line;
  int Col;
};
static SourceLocation CurLoc{};
static SourceLocation LexLoc{1,0};

//LexLoc记录词法当前读到的字符位置，CurLoc保存当前Token的起始位置
static int advance() {
  int ch =getchar();

  if (ch == '\n' || ch == '\r') {
    ++LexLoc.Line;
    LexLoc.Col=0;
  }
  else if (ch !=EOF) {
    ++LexLoc.Col;
  }

  return ch;
}


/// gettok - Return the next token from standard input.
static int gettok() {
  static int LastChar = ' ';

  // Skip any whitespace.
  while (isspace(LastChar))
    LastChar = advance();

  CurLoc =LexLoc;
  if (isalpha(LastChar) || LastChar == '_') { // identifier: [a-zA-Z][a-zA-Z0-9]*
    IdentifierStr = LastChar;
    while (isalnum((LastChar = advance())) || LastChar == '_')
      IdentifierStr += LastChar;

    if (IdentifierStr == "def")
      return tok_def;
    if (IdentifierStr == "extern")
      return tok_extern;
    if (IdentifierStr == "if")
      return tok_if;
    if (IdentifierStr == "then")
      return tok_then;
    if (IdentifierStr == "else")
      return tok_else;
    if (IdentifierStr == "for")
      return tok_for;
    if (IdentifierStr == "in")
      return tok_in;
    if (IdentifierStr == "binary")
      return tok_binary;
    if (IdentifierStr == "unary")
      return tok_unary;
    if (IdentifierStr == "var")
      return tok_var;
    return tok_identifier;
}

  if (isdigit(LastChar) || LastChar == '.') { // Number: [0-9.]+
    std::string NumStr;
    do {
      NumStr += LastChar;
      LastChar = advance();
    } while (isdigit(LastChar) || LastChar == '.');

    NumVal = strtod(NumStr.c_str(), nullptr);
    return tok_number;
  }

  if (LastChar == '#') {
    // Comment until end of line.
    do
      LastChar = advance();
    while (LastChar != EOF && LastChar != '\n' && LastChar != '\r');

    if (LastChar != EOF)
      return gettok();
  }

  // Check for end of file.  Don't eat the EOF.
  if (LastChar == EOF)
    return tok_eof;

  // Otherwise, just return the character as its ascii value.
  int ThisChar = LastChar;
  LastChar = advance();
  return ThisChar;
}

//===----------------------------------------------------------------------===//
// Abstract Syntax Tree (aka Parse Tree)
//===----------------------------------------------------------------------===//

namespace {

/// ExprAST - Base class for all expression nodes.
class ExprAST {
public:
  virtual ~ExprAST() = default;
  virtual llvm::Value * codegen() = 0;
  SourceLocation Loc;

  ExprAST(SourceLocation pos =CurLoc) : Loc(pos) {}

  int getLine() const {return Loc.Line;}
  int getCol() const {return Loc.Col;}
};

/// NumberExprAST - Expression class for numeric literals like "1.0".
class NumberExprAST : public ExprAST {
  double Val;

public:
  NumberExprAST(double Val) : Val(Val) {}
  llvm::Value * codegen()  override;
};

class IfExprAST : public ExprAST {
public:
  std::unique_ptr<ExprAST> Cond;
  std::unique_ptr<ExprAST> Then;
  std::unique_ptr<ExprAST> Else;

  IfExprAST(SourceLocation pos,std::unique_ptr<ExprAST> Cond,
            std::unique_ptr<ExprAST> Then,
            std::unique_ptr<ExprAST> Else)
            : ExprAST(pos),
              Cond (std::move(Cond)),
              Then(std::move(Then)),
              Else(std::move(Else))
            {}

  llvm::Value* codegen() override;
};

class ForExprAST : public ExprAST {
public:

  std::string VarName;
  std::unique_ptr<ExprAST> Start,End,Step,Body;

  ForExprAST(const std::string &name,
                    std::unique_ptr<ExprAST> start,
                    std::unique_ptr<ExprAST> end,
                    std::unique_ptr<ExprAST> step,
                    std::unique_ptr<ExprAST> body)
            :VarName(name),
            Start(std::move(start)),
            End(std::move(end)),
            Step(std::move(step)),
            Body(std::move(body))
            {}
  llvm::Value* codegen() override;
};



/// VariableExprAST - Expression class for referencing a variable, like "a".
class VariableExprAST : public ExprAST {
  std::string Name;

public:
  VariableExprAST(SourceLocation pos,const std::string &Name) : ExprAST(pos),Name(Name) {}
  llvm::Value * codegen()  override;

  const std::string& getName() const {
    return Name;
  }
};

using VarBinding = std::pair<std::string, std::unique_ptr<ExprAST>>;
class VarExprAST : public ExprAST {
public:
  std::vector<VarBinding> VarNames;
  std::unique_ptr<ExprAST> Body;

  VarExprAST(std::vector<VarBinding> vars, std::unique_ptr<ExprAST> body) 
  :VarNames(std::move(vars)),
  Body(std::move(body))
  {}

  llvm::Value* codegen() override;
};

class UnaryExprAST: public ExprAST {
public:
  char Opcode;
  std::unique_ptr<ExprAST> Operand;

  UnaryExprAST(char opcode,std::unique_ptr<ExprAST> operand)
  :Opcode(opcode),
  Operand(std::move(operand))
  {}

  llvm::Value* codegen() override;
};


/// BinaryExprAST - Expression class for a binary operator.
class BinaryExprAST : public ExprAST {
  char Op;
  std::unique_ptr<ExprAST> LHS, RHS;

public:
  BinaryExprAST(SourceLocation pos,char Op, std::unique_ptr<ExprAST> LHS,
                std::unique_ptr<ExprAST> RHS)
      :ExprAST(pos),Op(Op), LHS(std::move(LHS)), RHS(std::move(RHS)) {}

  llvm::Value * codegen()  override;
};

/// CallExprAST - Expression class for function calls.
class CallExprAST : public ExprAST {
  std::string Callee;
  std::vector<std::unique_ptr<ExprAST>> Args;

public:
  CallExprAST(SourceLocation pos,const std::string &Callee,
              std::vector<std::unique_ptr<ExprAST>> Args)
      : ExprAST(pos), Callee(Callee), Args(std::move(Args)) {}
  
  llvm::Value * codegen()  override;
};

/// PrototypeAST - This class represents the "prototype" for a function,
/// which captures its name, and its argument names (thus implicitly the number
/// of arguments the function takes).
class PrototypeAST {
  SourceLocation Loc;
  std::string Name;
  std::vector<std::string> Args;
  bool IsOperator;
  unsigned Precedence;

public:
  PrototypeAST(SourceLocation pos,const std::string &Name, std::vector<std::string> Args,bool isoperator =false, unsigned Prec = 0)
      : Loc(pos),Name(Name), Args(std::move(Args)),IsOperator(isoperator),Precedence(Prec){}

  const std::string &getName() const { return Name; }
  llvm::Function* codegen();

  bool IsUnaryOp() const {
    return IsOperator && Args.size() == 1;
  }

  bool IsBinaryOp() const {
    return IsOperator && Args.size()==2;
  }

  char GetOperatorName() const {
    assert(IsUnaryOp() || IsBinaryOp());
    return Name[Name.size()-1];
  }

  unsigned GetBinaryPrecedence() const {
    return Precedence;
  }

  unsigned getLine() const {
    return Loc.Line;
  }
};


/// FunctionAST - This class represents a function definition itself.
class FunctionAST {
  std::unique_ptr<PrototypeAST> Proto;
  std::unique_ptr<ExprAST> Body;

public:
  FunctionAST(std::unique_ptr<PrototypeAST> Proto,
              std::unique_ptr<ExprAST> Body)
              : Proto(std::move(Proto)), Body(std::move(Body)) {}
  llvm::Function* codegen();
            
};





} // end anonymous namespace

//===----------------------------------------------------------------------===//
// Parser
//===----------------------------------------------------------------------===//

/// CurTok/getNextToken - Provide a simple token buffer.  CurTok is the current
/// token the parser is looking at.  getNextToken reads another token from the
/// lexer and updates CurTok with its results.
static int CurTok;
static int getNextToken() { return CurTok = gettok(); }

/// BinopPrecedence - This holds the precedence for each binary operator that is
/// defined.
static std::map<char, int> BinopPrecedence;

/// GetTokPrecedence - Get the precedence of the pending binary operator token.
static int GetTokPrecedence() {
  if (!isascii(CurTok))
    return -1;

  // Make sure it's a declared binop.
  int TokPrec = BinopPrecedence[CurTok];
  if (TokPrec <= 0)
    return -1;
  return TokPrec;
}

/// LogError* - These are little helper functions for error handling.
std::unique_ptr<ExprAST> LogError(const char *Str) {
  fprintf(stderr, "Error: %s\n", Str);
  return nullptr;
}
std::unique_ptr<PrototypeAST> LogErrorP(const char *Str) {
  LogError(Str);
  return nullptr;
}

static std::unique_ptr<ExprAST> ParseExpression();

/// numberexpr ::= number
static std::unique_ptr<ExprAST> ParseNumberExpr() {
  auto Result = std::make_unique<NumberExprAST>(NumVal);
  getNextToken(); // consume the number
  return std::move(Result);
}

/// parenexpr ::= '(' expression ')'
static std::unique_ptr<ExprAST> ParseParenExpr() {
  getNextToken(); // eat (.
  auto V = ParseExpression();
  if (!V)
    return nullptr;

  if (CurTok != ')')
    return LogError("expected ')'");
  getNextToken(); // eat ).
  return V;
}

/// identifierexpr
///   ::= identifier
///   ::= identifier '(' expression* ')'
static std::unique_ptr<ExprAST> ParseIdentifierExpr() {
  std::string IdName = IdentifierStr;
  const SourceLocation idLoc = CurLoc;
  getNextToken(); // eat identifier.

  if (CurTok != '(') // Simple variable ref.
    return std::make_unique<VariableExprAST>(idLoc,IdName);

  // Call.
  getNextToken(); // eat (
  std::vector<std::unique_ptr<ExprAST>> Args;
  if (CurTok != ')') {
    while (true) {
      if (auto Arg = ParseExpression())
        Args.push_back(std::move(Arg));
      else
        return nullptr;

      if (CurTok == ')')
        break;

      if (CurTok != ',')
        return LogError("Expected ')' or ',' in argument list");
      getNextToken();
    }
  }

  // Eat the ')'.
  getNextToken();

  return std::make_unique<CallExprAST>(idLoc,IdName, std::move(Args));
}

static std::unique_ptr<ExprAST> ParseIfExpr() {
  const SourceLocation ifLoc =CurLoc;
  getNextToken();

  auto cond = ParseExpression();
  if (!cond) {
    return nullptr;
  }

  if (CurTok != tok_then) {
    return LogError("expected then");
  }

  getNextToken();

  auto thenExpr = ParseExpression();
  if (!thenExpr) {
    return nullptr;
  }

  if (CurTok!= tok_else) {
    return LogError("expected else");
  }

  getNextToken();
  auto elseExpr = ParseExpression();
  if (!elseExpr) {
    return nullptr;
  }

  return std::make_unique<IfExprAST>(ifLoc,std::move(cond),std::move(thenExpr),std::move(elseExpr));



}

static std::unique_ptr<ExprAST> ParseFroExpr () {
  getNextToken();
  if (CurTok !=tok_identifier)
    return LogError("expected variable name after for");

  std::string varName = IdentifierStr;
  getNextToken();

  if (CurTok !='=') {
    return LogError("expected  '=' after loop variable");
  }
  getNextToken();

  auto start = ParseExpression();
  if (!start) 
    return nullptr;
  if (CurTok !=',') 
    return LogError("expected ',' after loop start");
  
  getNextToken();

  auto end =ParseExpression();
  if (!end)
    return nullptr;

  std::unique_ptr<ExprAST> step;
  if (CurTok==',') {
    getNextToken();
    step = ParseExpression();
    if (!step) 
      return nullptr;
  }

  if (CurTok != tok_in) {
    return LogError("expected in after loop condition or step");
  }
  getNextToken();

  auto body = ParseExpression();
  if (!body)
    return nullptr;

  return std::make_unique<ForExprAST>(
      varName,std::move(start),std::move(end),std::move(step),std::move(body));
}

//var x = 2, y = x + 3, z in x + y + z
static std::unique_ptr<ExprAST> ParseVarExpr() {
  std::vector<VarBinding> vars;

  do {

    getNextToken();
    
    if (CurTok != tok_identifier)
      return LogError("Expected a variable name");

    std::string name = IdentifierStr;
    getNextToken();

    std::unique_ptr<ExprAST> init;
    
    if (CurTok == '=') {
      getNextToken();

      init = ParseExpression();

      if (!init) 
        return nullptr;
    }
    vars.emplace_back(std::move(name),std::move(init));
  }while (CurTok == ',');

  if (CurTok != tok_in)
    return LogError("Expected  'in' after variable declarations");
  
  getNextToken();
  auto body = ParseExpression();
  if (!body)
    return nullptr;
  

  return std::make_unique<VarExprAST>(std::move(vars),std::move(body));
}


/// primary
///   ::= identifierexpr
///   ::= numberexpr
///   ::= parenexpr
//    解析入口
static std::unique_ptr<ExprAST> ParsePrimary() {
  switch (CurTok) {
  default:
    return LogError("unknown token when expecting an expression");
  case tok_identifier:
    return ParseIdentifierExpr();
  case tok_number:
    return ParseNumberExpr();
  case '(':
    return ParseParenExpr();
  case tok_if:
    return ParseIfExpr();
  case tok_for:
    return ParseFroExpr();
  case tok_var:
    return ParseVarExpr();
  }
}


static std::unique_ptr<ExprAST> ParseUnary() {
  if (!isascii(CurTok) || CurTok=='(' || CurTok ==',') 
    return ParsePrimary();

  int Opc = CurTok;
  getNextToken();
  if (auto Operand = ParseUnary()) 
    return std::make_unique<UnaryExprAST>(Opc,std::move(Operand));

  return nullptr;
  
}

/// binoprhs
///   ::= ('+' primary)*
static std::unique_ptr<ExprAST> ParseBinOpRHS(int ExprPrec,
                                              std::unique_ptr<ExprAST> LHS) {
  // If this is a binop, find its precedence.
  while (true) {
    int TokPrec = GetTokPrecedence();

    // If this is a binop that binds at least as tightly as the current binop,
    // consume it, otherwise we are done.
    if (TokPrec < ExprPrec)
      return LHS;

    // Okay, we know this is a binop.
    int BinOp = CurTok;
    const SourceLocation binLoc = CurLoc;
    getNextToken(); // eat binop

    // Parse the primary expression after the binary operator.
    auto RHS = ParseUnary();
    if (!RHS)
      return nullptr;

    // If BinOp binds less tightly with RHS than the operator after RHS, let
    // the pending operator take RHS as its LHS.
    int NextPrec = GetTokPrecedence();
    if (TokPrec < NextPrec) {
      RHS = ParseBinOpRHS(TokPrec + 1, std::move(RHS));
      if (!RHS)
        return nullptr;
    }

    // Merge LHS/RHS.
    LHS =
        std::make_unique<BinaryExprAST>(binLoc,BinOp, std::move(LHS), std::move(RHS));
  }
}

/// expression
///   ::= primary binoprhs
///
static std::unique_ptr<ExprAST> ParseExpression() {
  auto LHS = ParseUnary();
  if (!LHS)
    return nullptr;
 
  return ParseBinOpRHS(0, std::move(LHS));
}

/// prototype
///   ::= id '(' id* ')'
static std::unique_ptr<PrototypeAST> ParsePrototype() {
  const SourceLocation fnLoc = CurLoc;
  std::string FnName;
  unsigned Kind =0;
  unsigned BinaryPrecedence = 30;
  switch (CurTok) {
    default:
      return LogErrorP("Expected function name in prototype");
    case tok_identifier:
      FnName =IdentifierStr;
      Kind = 0;
      getNextToken();
      break;
    case tok_unary:
      getNextToken();
      if (!isascii(CurTok)) 
        return LogErrorP("Expected unary operator");
      FnName = "unary";
      FnName +=(char)CurTok;
      Kind = 1;
      getNextToken();
      break;
    case tok_binary:
      getNextToken();


      if (!isascii(CurTok))
      return LogErrorP("Expected binary operatro");
      FnName = "binary";
      FnName += (char)CurTok;
      Kind = 2;
      getNextToken();

      if (CurTok == tok_number) {
        if (NumVal < 1 || NumVal > 100) 
          return LogErrorP("Invaild precedence: must be 1...100");

        BinaryPrecedence = (unsigned)NumVal;
        getNextToken();
      }
      break;
  }

  if (CurTok != '(')
    return LogErrorP("Expected '(' in prototype");

  std::vector<std::string> ArgNames;
  while (getNextToken() == tok_identifier)
    ArgNames.push_back(IdentifierStr);
  if (CurTok != ')')
    return LogErrorP("Expected ')' in prototype");

  // success.
  getNextToken(); // eat ')'.


  if (Kind && ArgNames.size() != Kind) 
    return LogErrorP("Invaild number of operands for operator");
  return std::make_unique<PrototypeAST>(fnLoc,FnName, std::move(ArgNames),Kind!=0,BinaryPrecedence);
}

/// definition ::= 'def' prototype expression
static std::unique_ptr<FunctionAST> ParseDefinition() {
  getNextToken(); // eat def.
  auto Proto = ParsePrototype();
  if (!Proto)
    return nullptr;

  if (auto E = ParseExpression())
    return std::make_unique<FunctionAST>(std::move(Proto), std::move(E));
  return nullptr;
}

/// toplevelexpr ::= expression
static std::unique_ptr<FunctionAST> ParseTopLevelExpr() {
  const SourceLocation fnLoc =CurLoc;
  if (auto E = ParseExpression()) {
    // Make an anonymous proto.
    auto Proto = std::make_unique<PrototypeAST>(fnLoc,"main",
                                                std::vector<std::string>());
    return std::make_unique<FunctionAST>(std::move(Proto), std::move(E));
  }
  return nullptr;
}

/// external ::= 'extern' prototype 这个是声明部分
static std::unique_ptr<PrototypeAST> ParseExtern() {
  getNextToken(); // eat extern.
  return ParsePrototype();
}


static std::unique_ptr<llvm::LLVMContext> TheContext; 
static std::unique_ptr<llvm::Module> TheModule;
static std::unique_ptr<llvm::orc::LLJIT> TheJIT;
static llvm::ExitOnError ExitOnErr;


llvm::Value* NumberExprAST::codegen() {
  return llvm::ConstantFP::get(*TheContext,llvm::APFloat(Val));
}

static std::map<std::string, llvm::AllocaInst*> NamedValues;
static std::unique_ptr<llvm::IRBuilder<>> Builder; 

static std::unique_ptr<llvm::DIBuilder> DBuilder;

struct DebugInfo {
  llvm::DICompileUnit* TheCU = nullptr;
  llvm::DIType* DblTy = nullptr;

  llvm::DIType* getDoubleTy() {
    if (!DblTy)
      DblTy = DBuilder->createBasicType("double",64,llvm::dwarf::DW_ATE_float);
    return DblTy;
  }

  std::vector<llvm::DIScope*> LexicalBlocks;

  void emitLocation(const ExprAST* node) {
    if (!node || LexicalBlocks.empty()) {
      Builder->SetCurrentDebugLocation(llvm::DebugLoc());
      return;
    }
    auto* scope = LexicalBlocks.back();
    Builder->SetCurrentDebugLocation(llvm::DILocation::get(
        *TheContext, node->getLine(), node->getCol(), scope));
  }
};

static DebugInfo KSDbgInfo;

static llvm::DISubroutineType* CreateFunctionType(unsigned numArgs) {
  auto* dbl =KSDbgInfo.getDoubleTy();

  llvm::SmallVector<llvm::Metadata*,8> types;
  types.push_back(dbl);
  for (unsigned i = 0; i < numArgs; ++i)
    types.push_back(dbl);

  return DBuilder->createSubroutineType(DBuilder->getOrCreateTypeArray(types));

}

static llvm::AllocaInst* CreateEntryBlockAlloca (llvm::Function* fn, llvm::StringRef name) {
  auto& entry = fn->getEntryBlock();
  llvm::IRBuilder<> tmp(&entry,entry.begin());
  return tmp.CreateAlloca(llvm::Type::getDoubleTy(*TheContext),nullptr,name);

}
static llvm::Value* LogErrorV(const char * message) {
    LogError(message);
    return nullptr;
  }

llvm::Value* VariableExprAST::codegen() {
  auto* slot = NamedValues[Name];
  if (!slot)
    return LogErrorV("Unknown variable name");

  KSDbgInfo.emitLocation(this);
  return Builder->CreateLoad(slot->getAllocatedType(), slot, Name);
}

llvm::Value* VarExprAST::codegen() {
  auto* fn =Builder->GetInsertBlock()->getParent();

  std::vector<llvm::AllocaInst*> oldBindings;

  for (auto& [name,init]: VarNames) {
    llvm::Value* value;
    if (init) {
      value = init->codegen();

      if (!value) 
        break;
    }
    else {
        value = llvm::ConstantFP::get(*TheContext,llvm::APFloat(0.0));
    }
    auto* slot = CreateEntryBlockAlloca(fn,name);
    Builder->CreateStore(value,slot);

    oldBindings.push_back(NamedValues[name]);
    NamedValues[name] = slot;
  }

  llvm::Value* result = nullptr;
  if (oldBindings.size() == VarNames.size()) 
    result = Body->codegen();

  for (std::size_t i =oldBindings.size();i > 0 ; --i) {
    const auto& name =VarNames[i-1].first;
    auto* old = oldBindings[i-1];

    if (old) 
      NamedValues[name] = old;
    else 
      NamedValues.erase(name);
  }

  return result;
}


static std::unique_ptr<llvm::FunctionPassManager> TheFPM;
static std::unique_ptr<llvm::LoopAnalysisManager> TheLAM;
static std::unique_ptr<llvm::FunctionAnalysisManager> TheFAM;
static std::unique_ptr<llvm::CGSCCAnalysisManager> TheCGAM;
static std::unique_ptr<llvm::ModuleAnalysisManager> TheMAM;

static std::unique_ptr<llvm::PassInstrumentationCallbacks> ThePIC;
static std::unique_ptr<llvm::StandardInstrumentations> TheSI;

static void InitializeModuleAndManagers(const llvm::TargetMachine& tm) {
  TheContext = std::make_unique<llvm::LLVMContext>();
  TheModule = std::make_unique<llvm::Module>("Kaleidoscope",*TheContext);
  //TheModule->setDataLayout(TheJIT->getDataLayout());
  const auto& triple = tm.getTargetTriple();
  TheModule->setTargetTriple(triple);
  TheModule->setDataLayout(triple.computeDataLayout());
  Builder = std::make_unique<llvm::IRBuilder<>>(*TheContext);

  TheFPM = std::make_unique<llvm::FunctionPassManager>();
  TheLAM = std::make_unique<llvm::LoopAnalysisManager>();
  TheFAM = std::make_unique<llvm::FunctionAnalysisManager>();
  TheCGAM = std::make_unique<llvm::CGSCCAnalysisManager>();
  TheMAM = std::make_unique<llvm::ModuleAnalysisManager>();
  ThePIC = std::make_unique<llvm::PassInstrumentationCallbacks>(); //回调登记表
  TheSI = std::make_unique<llvm::StandardInstrumentations>(*TheContext,true); //提供LLVM写好的标准回调
  TheSI->registerCallbacks(*ThePIC,TheMAM.get());

  TheFPM->addPass(llvm::PromotePass());
  TheFPM->addPass(llvm::InstCombinePass());
  TheFPM->addPass(llvm::ReassociatePass());
  TheFPM->addPass(llvm::GVNPass());
  TheFPM->addPass(llvm::SimplifyCFGPass());
  llvm::PassBuilder PB(nullptr,{},{},ThePIC.get());
  PB.registerModuleAnalyses(*TheMAM);
  PB.registerFunctionAnalyses(*TheFAM);
  PB.crossRegisterProxies(*TheLAM,*TheFAM,*TheCGAM,*TheMAM);


}


static llvm::Function* getFunction(const std::string & name);

llvm::Value* UnaryExprAST::codegen() {
  auto* operandValue = Operand->codegen();
  if (!operandValue) 
    return nullptr;
  
  auto* fn =getFunction(std::string("unary")+ Opcode);
  if (!fn) 
    return LogErrorV("Unknown unary operator");

  return Builder->CreateCall(fn,operandValue,"unop");

}


llvm::Value* BinaryExprAST::codegen() {
  if (Op == '=') {
    auto* target = dynamic_cast<VariableExprAST*>(LHS.get());

    if (!target) 
      return LogErrorV("Assignment requires a variable on the left");
  
    auto* value = RHS->codegen();
    if (!value)
      return nullptr;
    auto it = NamedValues.find(target->getName());
    if (it == NamedValues.end() || !it->second )
      return LogErrorV("Unknown variable name");

    KSDbgInfo.emitLocation(this);
    Builder->CreateStore(value, it->second);
    return value;
  }
  llvm::Value* left = LHS->codegen();
  llvm::Value* right = RHS->codegen();
  if (!left || !right) {
    return nullptr;
  }

  // 子表达式会改变 Builder 的当前位置，生成运算指令前恢复运算符的位置。
  KSDbgInfo.emitLocation(this);
  switch(Op) {
    case '+':
      return Builder->CreateFAdd(left,right,"sum");
    case '-':
      return Builder->CreateFSub(left,right,"diff");
    case '*':
      return Builder->CreateFMul(left,right,"product");
    case '/':
      return Builder->CreateFDiv(left,right,"quotient");
    case '<': {
      llvm::Value* cmp = Builder->CreateFCmpULT(left,right,"cmp");
      return Builder->CreateUIToFP(cmp,llvm::Type::getDoubleTy(*TheContext),"asdouble");
    }
      default:
      break;
  }

  llvm::Function *fn =getFunction(std::string("binary")+ Op);
  assert(fn && "binary operator not found!");


  llvm::Value* operands[] ={left, right};
  return Builder->CreateCall(fn,operands,"binop");
}

llvm::Value* IfExprAST::codegen() {
  auto* condValue = Cond->codegen();
  if (!condValue) {
    return nullptr;
  }

  KSDbgInfo.emitLocation(this);
  condValue = Builder->CreateFCmpONE(
    condValue,llvm::ConstantFP::get(*TheContext,llvm::APFloat(0.0)),
  "ifcond");

  auto* fn =Builder->GetInsertBlock()->getParent();
  auto* thenBB = llvm::BasicBlock::Create(*TheContext,"then",fn);
  auto* elseBB = llvm::BasicBlock::Create(*TheContext,"else",fn);
  auto* mergeBB = llvm::BasicBlock::Create(*TheContext,"ifcont",fn);
  Builder->CreateCondBr(condValue,thenBB,elseBB);
  //上面这个是类似于生成llvm的 br 指令

  Builder->SetInsertPoint(thenBB);
  auto* thenValue = Then->codegen();
  if (!thenValue)
    return nullptr;
  KSDbgInfo.emitLocation(Then.get());
  Builder->CreateBr(mergeBB);
  auto *thenEndBB = Builder->GetInsertBlock();

  Builder->SetInsertPoint(elseBB);
  auto* elseValue =Else->codegen();
  if (!elseValue)
    return nullptr;
  KSDbgInfo.emitLocation(Else.get());
  Builder->CreateBr(mergeBB); //这是生成跳转了。
  auto* elseEndBB = Builder->GetInsertBlock();

  Builder->SetInsertPoint(mergeBB);
  KSDbgInfo.emitLocation(this);
  auto* phi =Builder->CreatePHI(llvm::Type::getDoubleTy(*TheContext),2,"iftmp");
  phi->addIncoming(thenValue,thenEndBB);
  phi->addIncoming(elseValue,elseEndBB);
  return phi;
}

llvm::Value* ForExprAST::codegen() {
  auto* fn = Builder->GetInsertBlock()->getParent();
  auto* slot = CreateEntryBlockAlloca(fn,VarName);
  auto* startValue = Start->codegen();
  if (!startValue)
    return nullptr;
  
  Builder->CreateStore(startValue,slot);



  auto* loopBB = llvm::BasicBlock::Create(*TheContext,"loop",fn);

  Builder->CreateBr(loopBB);
  Builder->SetInsertPoint(loopBB);
  auto* oldValue = NamedValues[VarName];
  NamedValues[VarName] = slot;
  

  if (!Body->codegen())
    return nullptr;

  llvm::Value* stepValue =nullptr;
  if (Step) {
    stepValue = Step->codegen();
    if (!stepValue) 
      return nullptr;
  }
  else {
    stepValue = llvm::ConstantFP::get(*TheContext,llvm::APFloat(1.0));
  }
  
  auto* endCond = End->codegen();

  if (!endCond) {
    return nullptr;
  }


  auto* current = Builder->CreateLoad(slot->getAllocatedType(),slot,VarName);
  auto* nextVar = Builder->CreateFAdd(current,stepValue,"nextvar");
  Builder->CreateStore(nextVar,slot);
  endCond = Builder->CreateFCmpONE(endCond,llvm::ConstantFP::get(*TheContext,llvm::APFloat(0.0)),"loopcond");


  
  auto* afterBB = llvm::BasicBlock::Create(*TheContext,"afterloop",fn);

  Builder->CreateCondBr(endCond,loopBB,afterBB);
  Builder->SetInsertPoint(afterBB);


 
  
  if (oldValue) {
    NamedValues[VarName] = oldValue;
  }
  else {
    NamedValues.erase(VarName);
  }

  return llvm::ConstantFP::get(*TheContext,llvm::APFloat(0.0));
}

static std::map<std::string,std::unique_ptr<PrototypeAST>> FunctionsProtos;
static llvm::Function * getFunction(const std::string & name) {


  if (auto * fn = TheModule->getFunction(name)) {
    return fn;
  }
  auto it =FunctionsProtos.find(name);
  if (it== FunctionsProtos.end()){
    return nullptr;
  }
  return it->second->codegen();
}

llvm::Value* CallExprAST::codegen() {
  auto* fn =getFunction(Callee);
  if (!fn) {
    return LogErrorV("Unknown function");
  }
  if (fn->arg_size() != Args.size()){
    return LogErrorV("Incorrect number of arguments");
  }
  std::vector<llvm::Value*> argValues;
  for (const auto & arg:Args){
      llvm::Value* value = arg->codegen();
      if (!value) 
        return nullptr;
      argValues.push_back(value);
  }

  KSDbgInfo.emitLocation(this);
  return Builder->CreateCall(fn,argValues,"calltmp");

}

llvm::Function* PrototypeAST::codegen() {
  auto * doubleTy = llvm::Type::getDoubleTy(*TheContext);
  std::vector<llvm::Type*> argTypes(Args.size(),doubleTy);
  auto* fnType =llvm::FunctionType::get(doubleTy,argTypes,false);
  auto* fn = llvm::Function::Create(fnType, llvm::Function::ExternalLinkage,Name,TheModule.get());

  for (auto& arg : fn->args()) {
    arg.setName(Args[arg.getArgNo()]);
  }
  return fn;
}

llvm::Function* FunctionAST::codegen() {
  auto* decl = TheModule->getFunction(Proto->getName());
  auto* fn = decl ? decl : Proto->codegen();
  if (!fn)
    return nullptr;
  if (!fn->empty()) {
    LogErrorV("Function already defined");
    return nullptr;
  }

  auto* entry = llvm::BasicBlock::Create(*TheContext,"entry",fn);
  Builder->SetInsertPoint(entry);
  auto* cu =KSDbgInfo.TheCU;

  const unsigned line = Proto->getLine();

  auto* file =DBuilder->createFile(cu->getFilename(),cu->getDirectory());
  auto* sp = DBuilder->createFunction(file,
                                      Proto->getName(),
                                      llvm::StringRef(),
                                      file,
                                      line,
                                      CreateFunctionType(fn->arg_size()),
                                      line,
                                      llvm::DINode::FlagPrototyped,
                                      llvm::DISubprogram::SPFlagDefinition);
  fn->setSubprogram(sp);
  KSDbgInfo.LexicalBlocks.push_back(sp);
  KSDbgInfo.emitLocation(nullptr);

  NamedValues.clear();
  unsigned argIdx = 0;

  for (auto& arg : fn->args()) {
    auto* slot = CreateEntryBlockAlloca(fn, arg.getName());

    // DWARF 的形参编号从 1 开始，将每个形参关联到自己的栈槽。
    auto* param = DBuilder->createParameterVariable(
        sp, arg.getName(), ++argIdx, file, line, KSDbgInfo.getDoubleTy(), true);
    auto* loc = llvm::DILocation::get(*TheContext, line, 0, sp);
    DBuilder->insertDeclare(slot, param, DBuilder->createExpression(),
                            loc, Builder->GetInsertBlock());

    Builder->CreateStore(&arg, slot);
    NamedValues[arg.getName().str()] = slot;
  }

  KSDbgInfo.emitLocation(Body.get());

  if (auto* value = Body->codegen()) {
    Builder->CreateRet(value);
    if (!llvm::verifyFunction(*fn,&llvm::errs())) {
      //fn->print(llvm::outs());
      //TheFPM->run(*fn,*TheFAM);
      const std::string name = Proto->getName();
      if (name != "__anon_expr") {
        if (Proto->IsBinaryOp()) {
          BinopPrecedence[Proto->GetOperatorName()] = Proto->GetBinaryPrecedence();
        }
        FunctionsProtos[name] = std::move(Proto);
      }
      KSDbgInfo.LexicalBlocks.pop_back();
      return fn;
    }
  }
  KSDbgInfo.LexicalBlocks.pop_back();
  Builder->ClearInsertionPoint();
  if (decl) 
    fn->deleteBody();
  else
    fn->eraseFromParent();
  return nullptr;

}

//===----------------------------------------------------------------------===//
// Top-Level parsing
//===----------------------------------------------------------------------===//

static void HandleDefinition() {
  if (auto ast = ParseDefinition()) {
    if (!ast->codegen())
    {
      //fn->print(llvm::errs());
      llvm::errs() << "Error generating function definition\n";
    }
  }
  else 
    getNextToken();
}

static void HandleExtern() {
  auto proto = ParseExtern();
  if (!proto) {
    getNextToken();
    return;
  }
  if (proto->codegen()){
    //fn->print(llvm::errs());
    const std::string name =proto->getName();
    FunctionsProtos[name] = std::move(proto);
  }
  else
    llvm::errs() << "Error generating extern declaration\n";
}

static void HandleTopLevelExpression() {
  auto ast = ParseTopLevelExpr();
  if (!ast) {
    getNextToken();
    return;
  }
  if (!ast->codegen())
    llvm::errs() <<"Error generating top-level expression\n";
}

/// top ::= definition | external | expression | ';'
static void MainLoop() {
  while (true) {
    //fprintf(stderr, "ready> ");
    switch (CurTok) {
    case tok_eof:
      return;
    case ';': // ignore top-level semicolons.
      getNextToken();
      break;
    case tok_def:
      HandleDefinition();
      break;
    case tok_extern:
      HandleExtern();
      break;
    default:
      HandleTopLevelExpression();
      break;
    }
  }
}

//===----------------------------------------------------------------------===//
// Main driver code.
//===----------------------------------------------------------------------===//


extern "C" double printd(double value) {
  std::fprintf(stderr,"%f\n",value);
  return 0.0;
}

extern "C" double putchard(double value) {
  std::fputc(static_cast<int>(value),stderr);
  return 0.0;
}

int main(int argc,char** argv) {
  // Install standard binary operators.
  // 1 is lowest precedence.
  // llvm::InitializeNativeTarget();//注册本机目标的代码生成后端
  // llvm::InitializeNativeTargetAsmPrinter(); //注册该目标的汇编输出支持
  // llvm::InitializeNativeTargetAsmParser();//注册该目标的汇编解析支持

  llvm::InitializeAllTargetInfos();//注册各个目标架构的基本信息
  llvm::InitializeAllTargets();//注册各个架构的代码生成后端
  llvm::InitializeAllTargetMCs();//注册机器指令、寄存器、指令编码等底层组件
  llvm::InitializeAllAsmParsers();//注册汇编解析器
  llvm::InitializeAllAsmPrinters();//注册汇编输出组件
    
  llvm::Triple triple(llvm::sys::getDefaultTargetTriple());

  if (argc > 1) {
    llvm::StringRef arg(argv[1]);

    if (argc !=2 ||
        !arg.consume_front("--target=")||
        arg.empty()){
        llvm::errs() << "Usage: " << argv[0]
                    <<" [--target=<triple>]\n";
        return 1;
        }
  triple = llvm::Triple(arg);
  }


    std::string error;
    const auto* target = llvm::TargetRegistry::lookupTarget(triple,error);
    if (!target){
      llvm::errs() << triple.str() << " -> " << error << "\n";
      
      return 1;
    }

    const bool IsRV64 = triple.getArch() ==llvm::Triple::riscv64;
    const char* cpu = IsRV64 ? "generic-rv64" : "generic";

    const char* features = IsRV64 ? "+f,+d" : "";
    llvm::TargetOptions options;

    if (IsRV64)
      options.MCOptions.ABIName = "lp64d";

    std::unique_ptr<llvm::TargetMachine> tm (
       target->createTargetMachine(
        triple,
        cpu,
        features,
        options,
        llvm::Reloc::PIC_
       )
    );

    if (!tm) {
      llvm::errs() << "Cannot create TargetMachine for " << triple.str() << "\n";
      return 1;
    }

    /*llvm::errs() << "CPU=" << tm->getTargetCPU()
                << "features= " << tm->getTargetFeatureString()
                << "ABI= " << tm->Options.MCOptions.ABIName
                <<"\n";*/

                
  //llvm::errs() << triple.str() << " -> " << target->getName() << "\n";
  
  
  //TheJIT = ExitOnErr(llvm::orc::LLJITBuilder().create());
  InitializeModuleAndManagers(*tm); 
  TheModule->addModuleFlag(llvm::Module::Warning,
                            "Debug Info Version",
                            llvm::DEBUG_METADATA_VERSION);
  DBuilder = std::make_unique<llvm::DIBuilder>(*TheModule);
  auto* file =DBuilder->createFile("fib.ks",".");
  KSDbgInfo.TheCU = DBuilder->createCompileUnit(
                llvm::dwarf::DW_LANG_C,
                file,
                "Kaleidoscope Compiler",
                false,
                "",
                0
  );
  BinopPrecedence['='] = 2;
  BinopPrecedence['<'] = 10;
  BinopPrecedence['+'] = 20;
  BinopPrecedence['-'] = 20;
  BinopPrecedence['*'] = 40; // highest.
  BinopPrecedence['/'] = 40;

  // Prime the first token.
  //fprintf(stderr, "ready> ");
  getNextToken();

  // Run the main "interpreter loop" now.
  MainLoop();
  DBuilder->finalize();
  TheModule->print(llvm::errs(),nullptr);

#if 0
  std::error_code ec;
  llvm::raw_fd_ostream dest (
    "output.o",
    ec,
    llvm::sys::fs::OF_None);

  if (ec) {
    llvm::errs() << "Cannot open output.o" << ec.message() << "\n";
    return 1;
  }
    
  llvm::legacy::PassManager codegen;
  auto filetype = llvm::CodeGenFileType::ObjectFile;

  if (tm->addPassesToEmitFile(codegen,dest,nullptr,filetype)) {
    llvm::errs() << "Cannot emit an object file for" << triple.str() << "\n";
    return 1;
  } 

  codegen.run(*TheModule);
  dest.flush();
#endif
  return 0;
}
