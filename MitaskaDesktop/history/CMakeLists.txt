set(CMAKE_AUTOMOC ON)
add_library(mitaska_history STATIC
  HistoryBridge.cpp RecordingModule.cpp RecordingHistory.cpp RecordingTracker.cpp RecordingWidget.cpp
  ChatArchiveModule.cpp ChatArchiveService.cpp ChatArchiveExporter.cpp ChatArchiveWidget.cpp
  DeletedMessagesModule.cpp DeletedMessageArchive.cpp DeletedMessageWidget.cpp Rewind.h)
target_link_libraries(mitaska_history PUBLIC mitaska_modules)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  foreach(name HistoryBridge Rewind Recording DeletedMessages ChatArchive)
    add_executable(test_${name} tests/tst_${name}.cpp)
    target_link_libraries(test_${name} PRIVATE mitaska_history Qt6::Test)
    add_test(NAME ${name} COMMAND test_${name})
  endforeach()
endif()
