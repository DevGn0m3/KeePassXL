# KeePassXL additions. Included from src/CMakeLists.txt so that upstream's
# source lists don't need to change.
list(APPEND core_SOURCES xl/TemplateGenerator.cpp)
list(APPEND gui_SOURCES xl/TemplateGeneratorPage.cpp)
