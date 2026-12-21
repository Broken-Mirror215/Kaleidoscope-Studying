idf_component_register(SRCS "main.c")
set (WEIGH_OBJ "${CMAKE_CURRENT_LIST_DIR}/../../weigh.o")

set_source_files_properties(
    "${WEIGH_OBJ}"
    PROPERTIES EXTERNAL_OBJECT TRUE
)

target_sources(
    ${COMPONENT_LIB}
    PRIVATE "${WEIGH_OBJ}"
)