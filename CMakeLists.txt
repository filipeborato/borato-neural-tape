cmake_minimum_required(VERSION 3.22)
project(BoratoNT1 VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(CTest)
set(JUCE_DIR "C:/JUCE" CACHE PATH "JUCE checkout")
add_subdirectory("${JUCE_DIR}" juce EXCLUDE_FROM_ALL)

get_directory_property(version DIRECTORY "${JUCE_DIR}" DEFINITION PROJECT_VERSION)
if(NOT version VERSION_EQUAL "9.0.7")
    message(FATAL_ERROR "Use JUCE 9.0.7")
endif()

set(nt1_formats VST3)
if(BUILD_TESTING)
    list(APPEND nt1_formats Standalone)
endif()

juce_add_plugin(BoratoNT1
    COMPANY_NAME "Borato Company"
    BUNDLE_ID com.boratoaudio.nt1
    PLUGIN_MANUFACTURER_CODE Bora
    PLUGIN_CODE BNt1
    PRODUCT_NAME "Borato NT-1"
    COPY_PLUGIN_AFTER_BUILD FALSE
    FORMATS ${nt1_formats})

set(assets assets/generated)
set(master assets/Borato-NT1-Vector-Master.svg)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${master} ${assets}/layout-manifest.json)
file(SHA256 "${master}" master_hash)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${assets}/layout-manifest.json")
    file(READ "${assets}/layout-manifest.json" manifest)
    string(JSON asset_hash GET "${manifest}" sha256)
endif()
if(NOT master_hash STREQUAL asset_hash)
    message(FATAL_ERROR "Missing or stale NT-1 assets. Run python tools/generate_ui_assets.py")
endif()
file(GLOB_RECURSE artwork CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/${assets}" "${assets}/*.png")
list(TRANSFORM artwork PREPEND "${assets}/" OUTPUT_VARIABLE asset_files)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/panel.zip"
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${CMAKE_CURRENT_BINARY_DIR}/panel.zip" --format=zip layout-manifest.json ${artwork}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/${assets}"
    DEPENDS ${assets}/layout-manifest.json ${asset_files}
    VERBATIM)
juce_add_binary_data(PanelData SOURCES "${CMAKE_CURRENT_BINARY_DIR}/panel.zip")
function(check_pack id family tape rate speed quality hidden)
    set(model Models/Weights/${id}.bin)
    set(meta Models/Manifest/${id}.json)
    set(vector Tests/Vectors/${id}.test)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${model} ${meta} ${vector})
    file(READ "${meta}" json)
    set(normalization none)
    set(layout "f32le ih hh.T bias_ih bias_hh linear bias / rzn")
    set(input_channels 1)
    set(output_channels 1)
    set(ips "${speed}")
    file(SHA256 "${model}" sha256)
    file(SHA256 "${vector}" vector_sha256)
    foreach(key id family tape ips rate quality hidden normalization input_channels output_channels layout sha256 vector_sha256)
        string(JSON value GET "${json}" ${key})
        if(NOT "${value}" STREQUAL "${${key}}")
            message(FATAL_ERROR "Invalid ${key} for ${id}")
        endif()
    endforeach()
    set(weights ${weights} "${model}" PARENT_SCOPE)
endfunction()

foreach(host 44100 48000 96000)
    math(EXPR internal "${host} * 2")
    foreach(speed 3.75 7.5)
        check_pack(nt1-${host}-${speed} virtual-tape CHOWTape ${host} ${speed} STD 16)
        check_pack(nt1-hq-${internal}-${speed} virtual-tape CHOWTape ${internal} ${speed} HQ 32)
    endforeach()
    check_pack(nt1-akai-${host}-3.75 akai-4000d Scotch ${host} 3.75 STD 16)
    check_pack(nt1-hq-akai-${internal}-3.75 akai-4000d Scotch ${internal} 3.75 HQ 32)
    check_pack(nt1-akai-${host}-7.5 akai-4000d Maxell ${host} 7.5 STD 16)
    check_pack(nt1-hq-akai-${internal}-7.5 akai-4000d Maxell ${internal} 7.5 HQ 32)
endforeach()
juce_add_binary_data(TapeWeights HEADER_NAME TapeWeights.h NAMESPACE TapeWeights SOURCES ${weights})
target_sources(BoratoNT1 PRIVATE
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/UI/Artwork.cpp Source/UI/Panel.cpp Source/UI/PanelButtons.cpp Source/UI/PresetBar.cpp
    Source/Parameters/ParameterLayout.cpp Source/Parameters/Presets.cpp
    Source/Neural/CpuNeuralBackend.cpp Source/Neural/GpuPipeline.cpp Source/DSP/AudioEngine.cpp)
target_include_directories(BoratoNT1 PRIVATE Source)

target_compile_definitions(BoratoNT1 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
if(WIN32)
    target_compile_definitions(BoratoNT1 PUBLIC JUCE_ASIO=1)
endif()
target_link_libraries(BoratoNT1 PRIVATE TapeWeights PanelData juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)

if(BUILD_TESTING)
    add_executable(NeuralCheck Tests/Neural.cpp)
    target_include_directories(NeuralCheck PRIVATE Source)
    add_test(NAME ShippedModels COMMAND NeuralCheck Tests/Vectors validation/shipped.csv
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/vectors")
        add_test(NAME NeuralEquivalence COMMAND NeuralCheck "${CMAKE_CURRENT_BINARY_DIR}/vectors"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    target_sources(BoratoNT1 PRIVATE Tests/Validation.cpp Tests/Processing.cpp Tests/Pipeline.cpp)
    target_compile_definitions(BoratoNT1 PRIVATE NT1_TESTS=1)
    add_test(NAME NT1Standalone COMMAND BoratoNT1_Standalone --nt1-validate
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()


option(NT1_CUDA "Build experimental local CUDA backend" OFF)
set(NT1_CUDA_ARCH "sm_89" CACHE STRING "CUDA SM architecture passed to nvcc -arch")
set(NT1_CUDA_HOST_COMPILER "" CACHE STRING "Optional host C++ compiler passed to nvcc -ccbin")
if(NT1_CUDA)
    if(NOT MSVC AND NOT (UNIX AND NOT APPLE))
        message(FATAL_ERROR "CUDA backend requires Windows (MSVC) or Linux")
    endif()
    find_package(CUDAToolkit 12.4 REQUIRED)
    if(MSVC)
        if(NT1_CUDA_HOST_COMPILER)
            set(nvcc_host_args -ccbin "${NT1_CUDA_HOST_COMPILER}")
        else()
            get_filename_component(host_compiler "${CMAKE_CXX_COMPILER}" DIRECTORY)
            set(nvcc_host_args -ccbin "${host_compiler}")
        endif()
        set(nvcc_xcompiler -Xcompiler=/MD)
        set(device "${CMAKE_CURRENT_BINARY_DIR}/NT1Cuda.lib")
    else()
        set(nvcc_host_args "")
        if(NT1_CUDA_HOST_COMPILER)
            set(nvcc_host_args -ccbin "${NT1_CUDA_HOST_COMPILER}")
        endif()
        set(nvcc_xcompiler -Xcompiler=-fPIC)
        set(device "${CMAKE_CURRENT_BINARY_DIR}/libNT1Cuda.a")
    endif()
    add_custom_command(OUTPUT "${device}"
        COMMAND "${CUDAToolkit_NVCC_EXECUTABLE}" --lib -O3 -std=c++20 "-arch=${NT1_CUDA_ARCH}"
            --default-stream per-thread ${nvcc_xcompiler} ${nvcc_host_args}
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/Neural/CudaDevice.cu" -o "${device}"
        DEPENDS Source/Neural/CudaDevice.cu Source/Neural/CudaDevice.h Source/Neural/Gru.h VERBATIM)
    add_custom_target(CompileDevice DEPENDS "${device}")
    add_dependencies(BoratoNT1 CompileDevice)
    set_source_files_properties(Source/DSP/AudioEngine.cpp Source/Neural/GpuPipeline.cpp Tests/Validation.cpp
        PROPERTIES COMPILE_DEFINITIONS NT1_CUDA=1)
    target_link_libraries(BoratoNT1 PRIVATE "${device}" CUDA::cudart_static)
    if(BUILD_TESTING)
        add_executable(CudaCheck Tests/Cuda.cpp)
        target_include_directories(CudaCheck PRIVATE Source)
        add_dependencies(CudaCheck CompileDevice)
        target_link_libraries(CudaCheck PRIVATE "${device}" CUDA::cudart_static)
        add_test(NAME CudaCheck COMMAND CudaCheck WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
endif()
