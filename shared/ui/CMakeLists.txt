# TvShared.Ui: shared colours and sizes across the shell and its own programs.
# See ../DEVELOPMENT.md.

qt_add_library(tvshared_ui STATIC)

set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(tvshared_ui
    URI TvShared.Ui
    QML_FILES
        Caption.qml
        SectionGrid.qml
        Theme.qml
        WrapGrid.qml
    DEPENDENCIES
        QtQuick
        TARGET tvshared_input
)

target_link_libraries(tvshared_ui
    PUBLIC
        Qt6::Qml
        Qt6::Quick
        tvshared_input
)
