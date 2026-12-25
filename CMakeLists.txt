cmake_minimum_required(VERSION 3.21)

project(protoboard VERSION 0.1 LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)

if(PROJECT_IS_TOP_LEVEL)
    qt_standard_project_setup(REQUIRES 6.8)
endif()
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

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
        qml/ToolPalette.qml
        qml/ValueInput.qml
    SOURCES
        src/protoboard.hh src/protoboard.cpp
        src/session.hh src/session.cpp
        src/sourceadapter.hh src/sourceadapter.cpp
        src/scenariodata.hh src/scenariodata.cpp
        src/uistate.hh src/uistate.cpp
        src/noteimage.hh src/noteimage.cpp
)

target_include_directories(protoboard PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(protoboard PUBLIC Qt6::Gui Qt6::Qml Qt6::Quick)

# What a host links: the module and its static plugin, which the host's main.cpp pulls in
# with Q_IMPORT_QML_PLUGIN(ProtoboardPlugin).
add_library(protoboard_host INTERFACE)
target_link_libraries(protoboard_host INTERFACE protoboard protoboardplugin)
add_library(Protoboard::Protoboard ALIAS protoboard_host)

if(PROJECT_IS_TOP_LEVEL)
    add_subdirectory(example)
endif()
