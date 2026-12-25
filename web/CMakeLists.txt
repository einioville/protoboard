# The program that reviews a web project's rounds.
qt_add_executable(protoboard_web_app main.cpp)
set_target_properties(protoboard_web_app PROPERTIES OUTPUT_NAME protoboard-web CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_link_libraries(protoboard_web_app PRIVATE Protoboard::Web)
