cmake_minimum_required(VERSION 3.21)

project(protoboard VERSION 0.1 LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)

# Rounds of web pages need Qt WebEngine, which a host with only QML prototypes should not
# have to link: on by default only here, and only where the kit has it.
if(PROJECT_IS_TOP_LEVEL)
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS WebEngineQuick WebSockets)
endif()
if(TARGET Qt6::WebEngineQuick AND TARGET Qt6::WebSockets)
    set(protoboard_web_default ON)
else()
    set(protoboard_web_default OFF)
endif()
option(PROTOBOARD_WEB "Review web pages too (needs Qt WebEngine and Qt WebSockets)" ${protoboard_web_default})
if(PROTOBOARD_WEB)
    find_package(Qt6 6.8 REQUIRED COMPONENTS WebEngineQuick WebSockets)
elseif(PROJECT_IS_TOP_LEVEL)
    message(STATUS "protoboard: without web pages (PROTOBOARD_WEB is off, as when the kit has no Qt WebEngine)")
endif()

if(PROJECT_IS_TOP_LEVEL)
    qt_standard_project_setup(REQUIRES 6.8)
endif()
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

# What shows a page, only where it can be: it imports QtWebEngine.
if(PROTOBOARD_WEB)
    set(protoboard_web_qml qml/DevTools.qml qml/WebPage.qml)
    set(protoboard_web_resources qml/page.js)
endif()

# Static, so the review window links into the host app: a prototype file then loads in
# the host's own QML engine, next to the host's modules and singletons.
qt_add_library(protoboard STATIC)
set_target_properties(protoboard PROPERTIES AUTOMOC ON CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

qt_add_qml_module(protoboard
    URI Protoboard
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Protoboard
    QML_FILES
        qml/Style.js
        qml/ActionButton.qml
        qml/AnnotationLayer.qml
        qml/AnswersPanel.qml
        qml/Brief.qml
        qml/ColorInput.qml
        qml/DataButton.qml
        qml/DataField.qml
        qml/DataPanel.qml
        qml/DeviceMarks.qml
        qml/EndDialog.qml
        qml/Icon.qml
        qml/IconButton.qml
        qml/KeepToggle.qml
        qml/NoteBadge.qml
        qml/NoteField.qml
        qml/NoteRow.qml
        qml/NotesPanel.qml
        qml/ProtoPicker.qml
        qml/PrototypeRow.qml
        qml/PrototypeStrip.qml
        qml/Review.qml
        qml/ReviewSheet.qml
        qml/ReviewWindow.qml
        qml/ScenarioBar.qml
        qml/ScenarioChip.qml
        qml/ShortcutsHelp.qml
        qml/Stage.qml
        qml/StageArea.qml
        qml/Store.qml
        qml/SubmitPanel.qml
        qml/Tag.qml
        qml/Tip.qml
        qml/ToolPalette.qml
        qml/ValueInput.qml
        ${protoboard_web_qml}
    RESOURCES
        ${protoboard_web_resources}
    SOURCES
        src/protoboard.hh src/protoboard.cpp
        src/session.hh src/session.cpp
        src/sourceadapter.hh src/sourceadapter.cpp
        src/scenariodata.hh src/scenariodata.cpp
        src/uistate.hh src/uistate.cpp
        src/objecttree.hh src/objecttree.cpp
        src/elements.hh src/elements.cpp
        src/popups.hh src/popups.cpp
        src/convert.hh src/convert.cpp
        src/noteimage.hh src/noteimage.cpp
)

target_include_directories(protoboard PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(protoboard PUBLIC Qt6::Gui Qt6::Qml Qt6::Quick)

# What a host links: the module and its static plugin, which the host's main.cpp pulls in
# with Q_IMPORT_QML_PLUGIN(ProtoboardPlugin).
add_library(protoboard_host INTERFACE)
target_link_libraries(protoboard_host INTERFACE protoboard protoboardplugin)
add_library(Protoboard::Protoboard ALIAS protoboard_host)

# The same for a host whose rounds may have web pages in them, and the program that is the
# host for a project with no Qt app of its own.
if(PROTOBOARD_WEB)
    add_library(protoboard_web STATIC
        src/web.hh src/web.cpp
        src/webproject.hh src/webproject.cpp
    )
    set_target_properties(protoboard_web PROPERTIES AUTOMOC ON CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(protoboard_web PUBLIC protoboard_host PRIVATE Qt6::WebEngineQuick Qt6::WebSockets)
    add_library(Protoboard::Web ALIAS protoboard_web)
    add_subdirectory(web)
endif()

if(PROJECT_IS_TOP_LEVEL)
    add_subdirectory(example)
endif()
