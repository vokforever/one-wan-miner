cmake_minimum_required(VERSION 3.20)
project(QubitCoinMiner LANGUAGES CXX CUDA)

# Standards
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CUDA_STANDARD 14)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)

# Options
option(ENABLE_CUQUANTUM "Enable cuQuantum/cuStateVec integration if available" ON)
option(ENABLE_API "Enable embedded HTTP API server" ON)
option(ENABLE_JANSSON "Enable Jansson JSON library (if present)" ON)
option(ENABLE_NVML "Enable NVIDIA NVML linking (if present)" ON)

# Optimization flags
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

# Safe defaults
add_compile_definitions($<IF:$<CONFIG:Debug>,DEBUG,NDEBUG>)

# CUDA archs
if(NOT CMAKE_CUDA_ARCHITECTURES)
  # Ada (89) by default; allow override via -DCMAKE_CUDA_ARCHITECTURES
  set(CMAKE_CUDA_ARCHITECTURES 89)
endif()

# Common flags
# Toolchain-conditional warnings: MSVC uses /W4, GCC/Clang use -Wall/-Wextra
if (MSVC)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W4")
  set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} -use_fast_math -Xcompiler=/W4")
else()
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wno-unknown-pragmas")
  set(CMAKE_CUDA_FLAGS "${CMAKE_CUDA_FLAGS} -use_fast_math -Xcompiler=-Wall,-Wextra")
endif()

# Include paths (local + vendor single-headers)
include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/vendor
)

# Core CUDA toolkit
find_package(CUDAToolkit REQUIRED)

# Optional third-party (quiet to keep build portable)
find_package(Threads QUIET)
find_package(CURL QUIET)
find_package(OpenSSL QUIET)

# Jansson (optional)
if(ENABLE_JANSSON)
  find_package(Jansson QUIET)
  if(NOT Jansson_FOUND)
    message(STATUS "Jansson not found via CMake; continuing without it. Toggle with -DENABLE_JANSSON=OFF to silence.")
    set(ENABLE_JANSSON OFF)
  endif()
endif()

# NVML (optional)
set(NVML_LIBRARY "" CACHE FILEPATH "Path to NVML library (nvml.lib on Windows, libnvidia-ml.so on Linux)")
if(ENABLE_NVML)
  if(NOT NVML_LIBRARY)
    find_library(NVML_LIBRARY
      NAMES nvidia-ml nvml
      PATHS
        $ENV{ProgramFiles}/NVIDIA Corporation/NVSMI
        $ENV{ProgramW6432}/NVIDIA Corporation/NVSMI
        /usr/lib /usr/lib64 /usr/local/lib /usr/local/lib64
        /usr/lib/wsl/lib
    )
  endif()
  if(NVML_LIBRARY)
    message(STATUS "Found NVML: ${NVML_LIBRARY}")
    add_library(NVML::nvml UNKNOWN IMPORTED)
    set_target_properties(NVML::nvml PROPERTIES
      IMPORTED_LOCATION "${NVML_LIBRARY}"
    )
  else()
    message(STATUS "NVML not found; continuing without it. Use -DNVML_LIBRARY=... to provide path.")
    set(ENABLE_NVML OFF)
  endif()
endif()

# cuQuantum/cuStateVec (optional)
set(CUQUANTUM_ROOT "" CACHE PATH "Root of cuQuantum install (contains include and lib)")
set(CUQUANTUM_INCLUDE_DIR "" CACHE PATH "Path to cuQuantum includes (custatevec.h)")
set(CUQUANTUM_LIBRARY "" CACHE FILEPATH "Path to cuQuantum library (custatevec)")
if(ENABLE_CUQUANTUM)
  # Provide Windows default hint (user confirmed installation path)
  if(WIN32 AND NOT CUQUANTUM_ROOT)
    set(CUQUANTUM_ROOT "C:/Program Files/NVIDIA/cuQuantum")
  endif()

  if(NOT CUQUANTUM_INCLUDE_DIR)
    if(CUQUANTUM_ROOT)
      set(_cuq_inc_hints "${CUQUANTUM_ROOT}/include")
    endif()
    find_path(CUQUANTUM_INCLUDE_DIR NAMES custatevec.h PATHS
      ${_cuq_inc_hints}
      /usr/local/include /usr/include
      $ENV{CUDA_HOME}/include $ENV{CUDA_PATH}/include
    )
  endif()

  if(NOT CUQUANTUM_LIBRARY)
    if(CUQUANTUM_ROOT)
      if(WIN32)
        set(_cuq_lib_hints "${CUQUANTUM_ROOT}/lib/x64")
      else()
        set(_cuq_lib_hints "${CUQUANTUM_ROOT}/lib" "${CUQUANTUM_ROOT}/lib64" "${CUQUANTUM_ROOT}/lib/x64")
      endif()
    endif()
    find_library(CUQUANTUM_LIBRARY NAMES custatevec PATHS
      ${_cuq_lib_hints}
      /usr/local/lib /usr/lib
      $ENV{CUDA_HOME}/lib64 $ENV{CUDA_PATH}/lib/x64
    )
  endif()

  if(CUQUANTUM_INCLUDE_DIR AND CUQUANTUM_LIBRARY)
    message(STATUS "Found cuQuantum: ${CUQUANTUM_INCLUDE_DIR}, ${CUQUANTUM_LIBRARY}")
    add_compile_definitions(HAVE_CUQUANTUM)
    include_directories(${CUQUANTUM_INCLUDE_DIR})
  else()
    message(STATUS "cuQuantum not found; building without cuStateVec. Toggle with -DENABLE_CUQUANTUM=OFF to silence, or pass -DCUQUANTUM_ROOT=\"C:/Program Files/NVIDIA/cuQuantum\"")
    set(ENABLE_CUQUANTUM OFF)
  endif()
endif()

# Sources
set(SRC_CPP
  main.cpp
  api/ApiServer.cpp
  miner/Miner.cpp
  stratum/StratumClient.cpp
  utils/Logger.cpp
  utils/Config.cpp
  utils/Stats.cpp
)

set(SRC_CUDA
  miner/QhashSolver.cu
  miner/qhash_custatevec.cu
)

# Executable
add_executable(qubitcoin-miner
  ${SRC_CPP}
  ${SRC_CUDA}
)

# CUDA language for .cu
set_source_files_properties(${SRC_CUDA} PROPERTIES LANGUAGE CUDA)

# Link core CUDA runtime
target_link_libraries(qubitcoin-miner
  PRIVATE
    CUDA::cudart
)
# Ensure cuQuantum library is linked when found
if(CUQUANTUM_LIBRARY)
  # custatevec depends on CUDA driver on Linux; link it explicitly
  find_package(CUDAToolkit REQUIRED)
  if (TARGET CUDA::cuda_driver)
    target_link_libraries(qubitcoin-miner PRIVATE CUDA::cuda_driver)
  endif()
  target_link_libraries(qubitcoin-miner PRIVATE ${CUQUANTUM_LIBRARY})
  target_compile_definitions(qubitcoin-miner PRIVATE HAVE_CUQUANTUM)
endif()

# Optional libs (link if found)
if(Threads_FOUND)
  target_link_libraries(qubitcoin-miner PRIVATE Threads::Threads)
endif()
if(CURL_FOUND)
  target_link_libraries(qubitcoin-miner PRIVATE CURL::libcurl)
endif()
if(OPENSSL_FOUND)
  target_link_libraries(qubitcoin-miner PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()
if(ENABLE_JANSSON)
  target_link_libraries(qubitcoin-miner PRIVATE Jansson::jansson)
endif()
if(ENABLE_NVML)
  target_link_libraries(qubitcoin-miner PRIVATE NVML::nvml)
endif()
if(CUQUANTUM_LIBRARY)
  # Already linked above; keep block but avoid double-linking
  # Ensure definition is set in case alternative path skips previous section
  target_compile_definitions(qubitcoin-miner PRIVATE HAVE_CUQUANTUM)
endif()

# Definitions
if(ENABLE_API)
  target_compile_definitions(qubitcoin-miner PRIVATE ENABLE_API)
endif()

# Install
install(TARGETS qubitcoin-miner RUNTIME DESTINATION bin)

# NVML (optional)
find_library(NVML_LIBRARY nvidia-ml PATHS /usr/lib /usr/lib64 /usr/local/lib)
if(NVML_LIBRARY)
  target_link_libraries(qubitcoin-miner PRIVATE ${NVML_LIBRARY})
  target_compile_definitions(qubitcoin-miner PRIVATE HAVE_NVML)
endif()

# Threads if needed in future (std::thread is okay without pthread on Linux, but just in case)
find_package(Threads)
if(Threads_FOUND)
  target_link_libraries(qubitcoin-miner PRIVATE Threads::Threads)
endif()

# Install
install(TARGETS qubitcoin-miner RUNTIME DESTINATION bin)
