# Built by .github/workflows/foobar-component.yml, which also fetches the two SDKs:
#   sdk/                  foobar2000 SDK
#   sdk/columns_ui-sdk/   Columns UI SDK
cmake_minimum_required(VERSION 3.25)
project(foo_remote_music LANGUAGES CXX)

set(SDK "${CMAKE_CURRENT_SOURCE_DIR}/sdk" CACHE PATH "foobar2000 SDK")
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(ARCH x64)
else()
  set(ARCH Win32)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(UNICODE _UNICODE NOMINMAX _WINDOWS)
add_compile_options(/utf-8 /MP)
include_directories("${SDK}" "${SDK}/foobar2000")

file(GLOB SDK_SOURCES "${SDK}/pfc/*.cpp" "${SDK}/foobar2000/SDK/*.cpp")
list(FILTER SDK_SOURCES EXCLUDE REGEX "(nix|obj-c|apple|pfc-fb2k-hooks)") # not in the SDK projects for Windows
add_library(fb2k_sdk STATIC ${SDK_SOURCES})
target_compile_options(fb2k_sdk PRIVATE /W0)

add_library(foo_remote_music SHARED
  favourites.cpp
  buttons.cpp
  "${SDK}/foobar2000/foobar2000_component_client/component_client.cpp"
  "${SDK}/columns_ui-sdk/ui_extension.cpp")
target_link_libraries(foo_remote_music PRIVATE
  fb2k_sdk "${SDK}/foobar2000/shared/shared-${ARCH}.lib" gdiplus shlwapi)
