cmake_minimum_required(VERSION 3.21)
project(GitHubWidget VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

qt_add_executable(GitHubWidget MACOSX_BUNDLE
    src/main.cpp
    src/GitHubClient.h   src/GitHubClient.cpp
    src/Widgets.h        src/Widgets.cpp
    src/DashboardWindow.h src/DashboardWindow.cpp
)

target_link_libraries(GitHubWidget PRIVATE Qt6::Widgets Qt6::Network)

set_target_properties(GitHubWidget PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER com.wangchaozhi.githubwidget
    MACOSX_BUNDLE_BUNDLE_NAME "GitHub Widget"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)
