cmake_minimum_required(VERSION 3.16)
project(encrypted_payload_regression LANGUAGES CXX)
enable_testing()
set(ROOT ../..)
add_executable(encrypted_payload_regression
  test_encrypted_payload.cpp
  ${ROOT}/src/Packet.cpp
  ${ROOT}/src/Mesh.cpp
  ${ROOT}/src/Dispatcher.cpp
  ${ROOT}/src/Utils.cpp)
target_compile_features(encrypted_payload_regression PRIVATE cxx_std_17)
# Real packet/routing code; existing host mocks supply Stream/AES/SHA256 only.
target_include_directories(encrypted_payload_regression PRIVATE ${ROOT}/src ${ROOT}/test/mocks)
if(MSVC)
  target_compile_definitions(encrypted_payload_regression PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME encrypted_payload_regression COMMAND encrypted_payload_regression)
