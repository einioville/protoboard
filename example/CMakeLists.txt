# A minimal host: a Qt Quick app with one QML module of its own (Demo), which opens
# protoboard's review window when started with `--protoboard <round dir>`. PowerHistory
# is the kind of data a round cannot pass in as properties: a singleton the backend fills
# with binary replies; PowerHistorySource is how protoboard fills it instead.
qt_add_executable(protoboard_example main.cpp)

qt_add_qml_module(protoboard_example
    URI Demo
    QML_FILES
        Main.qml
        StatusTile.qml
        PowerGraph.qml
        PowerPeak.qml
    SOURCES
        powerhistory.hh powerhistory.cpp
        powersource.hh powersource.cpp
)

target_link_libraries(protoboard_example PRIVATE Qt6::Quick Protoboard::Protoboard)
