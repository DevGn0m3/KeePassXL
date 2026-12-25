# KeePassXL additions. Included from src/CMakeLists.txt so that upstream's
# source lists don't need to change.
list(APPEND core_SOURCES
        xl/BrandTranslator.cpp
        xl/ImportSettings.cpp
        xl/MaskedAttachments.cpp
        xl/MaskedAttributes.cpp
        xl/MaskedKey.cpp
        xl/MaskedText.cpp
        xl/MasterPassword.cpp
        xl/ScrubbingFree.cpp
        xl/StrongKdf.cpp
        xl/TemplateGenerator.cpp
        xl/WordListImporter.cpp)
list(APPEND gui_SOURCES
        xl/AppearanceDialog.cpp
        xl/Design.cpp
        xl/IconPack.cpp
        xl/DuplicateFinder.cpp
        xl/DuplicatesPage.cpp
        xl/EmergencyKit.cpp
        xl/ImportWordListDialog.cpp
        xl/ModernStyle.cpp
        xl/ProtectionPage.cpp
        xl/xl.qrc
        xl/TemplateGeneratorPage.cpp)
if(KPXC_FEATURE_NETWORK)
    list(APPEND gui_SOURCES
            xl/SiteChecker.cpp
            xl/SitesPage.cpp)
endif()
