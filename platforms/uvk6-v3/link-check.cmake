# CI-only integration: keep the pinned upstream checkout pristine in Git.
# Link all Triple sources into the reference executable; not a flashable release.
get_filename_component(TR_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(READ "${TR_ROOT}/triple/core.mk" TR_MANIFEST)
string(REGEX MATCHALL "triple/[a-z_]+\\.o" TR_OBJS "${TR_MANIFEST}")
foreach(obj IN LISTS TR_OBJS)
  string(REGEX REPLACE "\\.o$" ".c" src "${obj}")
  target_sources(${EXE_NAME} PRIVATE "${TR_ROOT}/${src}")
endforeach()
foreach(src ui probe_hw rx_hw uart_hw flash_hw nor_store storage_bridge tx_hw runtime_hw factory_hw)
  target_sources(${EXE_NAME} PRIVATE "${TR_ROOT}/platforms/uvk6-v3/${src}.c")
endforeach()
target_include_directories(${EXE_NAME} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/App" "${TR_ROOT}")

target_compile_definitions(${EXE_NAME} PRIVATE TR_V3_STANDALONE=1 TR_V3_TRANSACTIONAL_STORAGE=1 TR_V3_ENABLE_TX=1)

# The physical flash primitives are compiled in the upstream App target.
target_compile_definitions(App INTERFACE TR_V3_TRANSACTIONAL_STORAGE=1)

# Display only the common firmware version, not the hardware revision.
string(REGEX REPLACE "-V3$" "" TR_SPLASH_VERSION "${VERSION_STRING_2}")
target_compile_definitions(${EXE_NAME} PRIVATE TR_SPLASH_VERSION="${TR_SPLASH_VERSION}")
