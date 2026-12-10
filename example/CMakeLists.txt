# A minimal host: a Qt Quick app with one QML module of its own (Demo), which opens
# protoboard's review window when started with `--protoboard <round dir>`.
qt_add_executable(protoboard_example main.cpp)

qt_add_qml_module(protoboard_example
    URI Demo
    QML_FILES
        Main.qml
        StatusTile.qml
)

target_link_libraries(protoboard_example PRIVATE Qt6::Quick Protoboard::Protoboard)
