# banana-booksource

给 BananaOS 用的独立阅读书源程序。它不是 BananaOS 的分支，也不进 `JorreFog/BananaLinux`。装到掌机上时，它是一个单独的 Port。

同一份程序按机型打开不同的解析档位：

| 机型 | 条件 | 档位 |
| --- | --- | --- |
| RG DS Plus | 型号含 `rg-ds-plus`，或内存不超过 1.5 GB | 静态规则：CSS、JSONPath、`##替换##` |
| RG DS | 型号是 RG DS，且内存高于 1.5 GB | 在静态规则之外，接受脚本规则和 `webView` 规则 |

`BBS_TIER=static|script|webview` 可以手动覆盖。低内存机器即使被认成 RG DS，默认也停在静态档。

## 现在能做的

- 导入阅读书源 JSON（一个对象，或一个数组）。
- 在静态档解析 CSS 选择器（标签、`.class`、`#id`、后代、`@text`、`@href`）、`$.a.b[0]`，以及规则末尾的 `##正则##替换`。
- 书源里出现 `@js:`、`<js>`、复杂 `{{ }}` 或 `webView` 时，Plus 直接标成这台机不支持。RG DS 的档位会收下这些规则，但这一版还没有接上 QuickJS 和 WebKit，运行时会返回 `engine`，不会假装已经抓到正文。

## 界面预览

双屏稿在 `preview/render_ui.py`，分辨率按 RG DS 的 640×480。日常入口是书库；打开一本书后，上屏只留正文，下屏是目录、菜单和按键。书源只在设置里维护。推送到 GitHub 后，Actions 在虚拟机里画出截图并放到构件 `ui-shots`。这是界面稿，还不是掌机上的成品画面。

## 构建

```sh
make
make test
./build/banana-booksource tier
./build/banana-booksource check sources.json
./build/banana-booksource apply --rule '.author@text' --html page.html
```

交叉编译：`make CROSS=aarch64-linux-gnu-`。

BananaOS 上用 `port/launch.sh`。它读取 `/proc/device-tree/model`、`compatible` 和 `MemTotal`，再执行旁边的 `banana-booksource`。

## 许可证

MIT。规则格式对齐阅读的书源 JSON，代码是单独写的，不包含阅读或 BananaOS 的源码。
