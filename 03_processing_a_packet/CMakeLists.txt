set(TARGET_NAME "processing_a_packet")

add_executable(${TARGET_NAME}
  main.cpp
)

target_compile_options(${TARGET_NAME} PRIVATE -march=native)

target_include_directories(${TARGET_NAME} PRIVATE
/usr/include/dpdk
/usr/include/x86_64-linux-gnu/dpdk/
)

include(../dpdk-tutorials.cmake)

target_compile_definitions(${TARGET_NAME} PRIVATE
  RTE_SDK=/usr/local/
  RTE_TARGET=x86_64-default-linuxapp-gcc
)

target_link_libraries(${TARGET_NAME} PUBLIC
  -lrte_eal
  -lrte_ethdev
  -lrte_mempool
  -lrte_mbuf
  -lrte_ring
)
