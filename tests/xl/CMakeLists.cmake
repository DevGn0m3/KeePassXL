# KeePassXL tests. Included from tests/CMakeLists.txt.
add_unit_test(NAME testxltemplate SOURCES xl/TestTemplateGenerator.cpp LIBS ${TEST_LIBRARIES})
add_unit_test(NAME testxlhooks SOURCES xl/TestHooks.cpp LIBS testsupport cli ${TEST_LIBRARIES})
set_tests_properties(testxlhooks PROPERTIES ENVIRONMENT "LANG=en_US.UTF-8;QT_QPA_PLATFORM=offscreen")
add_unit_test(NAME testxlmemory SOURCES xl/TestMemory.cpp LIBS ${TEST_LIBRARIES})
add_unit_test(NAME testxlimporter SOURCES xl/TestWordListImporter.cpp LIBS testsupport ${TEST_LIBRARIES})
set_tests_properties(testxlimporter PROPERTIES ENVIRONMENT "LANG=en_US.UTF-8;QT_QPA_PLATFORM=offscreen")
