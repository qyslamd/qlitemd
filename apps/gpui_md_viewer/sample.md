# gpui_md_viewer 功能验证

这是一个用于验证 Rust + GPUI 复刻版的样例文档。

## 公式与 Mermaid

行内公式：$x^2 + y^2 = z^2$。

块级公式：

$$
\int_0^1 x^2 \, dx = \frac{1}{3}
$$

```mermaid
graph TD
  A[Markdown] --> B[qlitemd_mdhtml_c]
  B --> C[litehtml layout]
  C --> D[GPUI canvas paint]
```

## 代码块

```cpp
#include <cstdio>
int main() {
    std::printf("hello gpui_md_viewer\n");
    return 0;
}
```

## 表格

| 模块 | 职责 |
| --- | --- |
| `mdhtml.rs` | 调用 qlitemd_mdhtml_c |
| `bridge.rs` | litehtml layout + GPUI 绘制 |
| `html.rs` | HTML、主题 CSS、SVG 资产组装 |

## 列表与引用

- 第一项
- 第二项
- 第三项

> 引用块：验证左边框和文字缩进。

[跳到表格](#表格)
