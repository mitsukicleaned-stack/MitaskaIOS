set(CMAKE_AUTOMOC ON)
add_library(mitaska_extensions STATIC
  Extensions.cpp TimeModule.cpp TimeService.cpp
  CommandPaletteController.cpp CommandPaletteModule.cpp CommandPaletteWidget.cpp CommandRegistry.cpp
  FocusService.cpp FocusModule.cpp
  ActivityHistory.cpp ActivityTracker.cpp ActivityWidget.cpp ActivityModule.cpp)
target_link_libraries(mitaska_extensions PUBLIC mitaska_modules)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  foreach(name Time CommandPalette Focus Activity Lifecycle)
    add_executable(test_${name} tests/tst_${name}.cpp)
    target_link_libraries(test_${name} PRIVATE mitaska_extensions Qt6::Test)
    add_test(NAME ${name} COMMAND test_${name})
  endforeach()
endif()
