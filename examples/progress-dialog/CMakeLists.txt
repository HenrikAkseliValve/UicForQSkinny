#############################################
# Build progress-dialog example.            #
#############################################
project(progress-dialog VERSION 1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 REQUIRED COMPONENTS Core CorePrivate Gui Quick QuickPrivate OpenGLPrivate)
find_package(QSkinny REQUIRED)

qt_standard_project_setup()

setup_qskinnyuic()
add_qskinnyuic_target(${PROJECT_SOURCE_DIR}/main.qskui main.hpp)
qt_add_executable(progress-dialog
main.cpp
)
add_dependencies(progress-dialog main.hpp)

target_compile_definitions(progress-dialog PRIVATE PROG_VERSION=${PROJECT_VERSION})

target_link_libraries(progress-dialog PUBLIC Qt6::Core)
target_link_libraries(progress-dialog PUBLIC Qt6::Gui)
target_link_libraries(progress-dialog PUBLIC Qt6::Quick)
target_link_libraries(progress-dialog PUBLIC Qsk::QSkinny)