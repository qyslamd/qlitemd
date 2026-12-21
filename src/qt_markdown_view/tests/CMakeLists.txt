# 文档预览的渲染判据。旧渲染链路（Markdown→HTML、QuickJS 高亮/公式/Mermaid、
# worker 池）已全部迁入 core_sdk，核心行为由 tests/mdhtml 覆盖；本目录只测
# Qt 封装层、主题、缓存、查找、打印、导出与 qlitehtml 交互。
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/support)

add_unit_test(
    NAME test_mermaid_svg_cleanup
    SOURCES mermaid_svg_cleanup_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_markdown_render_context
    SOURCES render_context_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_render_diagnostics
    SOURCES render_diagnostics_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_markdown_theme
    SOURCES theme_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_css_override
    SOURCES css_override_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_css_override PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_render_cache
    SOURCES render_cache_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_layout_debounce
    SOURCES layout_debounce_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_layout_debounce PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_qlitehtml_image
    SOURCES qlitehtml_image_test.cpp
    LIBS qlitehtml
    INCLUDES ${QLITEMD_QLITEHTML_DIR}/src
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_qlitehtml_image PROPERTIES TIMEOUT 30)

add_unit_test(
    NAME test_qlitehtml_selection
    SOURCES qlitehtml_selection_test.cpp
    LIBS qlitehtml
    INCLUDES ${QLITEMD_QLITEHTML_DIR}/src
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_qlitehtml_selection PROPERTIES TIMEOUT 30)

add_unit_test(
    NAME test_render_toggles
    SOURCES render_toggles_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_render_toggles PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_markdown_blocks
    SOURCES markdown_blocks_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Widgets Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_markdown_blocks PROPERTIES TIMEOUT 120)

add_unit_test(
    NAME test_markdown_view
    SOURCES markdown_view_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Core
    LABELS MARKDOWN
)

add_unit_test(
    NAME test_markdown_view_actions
    SOURCES markdown_view_actions_test.cpp
    LIBS qlitemd::qt_markdown_view
    QT_MODULES Widgets PrintSupport Test
    LABELS MARKDOWN
    NO_GTEST_MAIN
)
set_tests_properties(test_markdown_view_actions PROPERTIES TIMEOUT 120)
