# KeePassXL additions. Included from src/CMakeLists.txt so that upstream's
# source lists don't need to change.
list(APPEND core_SOURCES
        xl/BrandTranslator.cpp
        xl/ImportSettings.cpp
        xl/MaskedAttributes.cpp
        xl/MaskedKey.cpp
        xl/ScrubbingFree.cpp
        xl/TemplateGenerator.cpp
        xl/WordListImporter.cpp)
list(APPEND gui_SOURCES
        xl/DuplicateFinder.cpp
        xl/DuplicatesPage.cpp
        xl/ImportWordListDialog.cpp
        xl/ModernStyle.cpp
        xl/xl.qrc
        xl/TemplateGeneratorPage.cpp)
