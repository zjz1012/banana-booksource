# banana-booksource

给 BananaOS 用的独立阅读书源程序。它不是 BananaOS 的分支，也不进 `JorreFog/BananaLinux`。装到掌机上时，它是一个单独的 Port。

同一份程序按机型打开不同的解析档位：

| 机型 | 条件 | 档位 |
| --- | --- | --- |
| RG DS Plus | 型号含 `rg-ds-plus`，或内存不超过 1.5 GB | 静态规则：CSS、JSONPath、`##替换##` |
| RG DS | 型号是 RG DS，且内存高于 1.5 GB | 在静态规则之外，接受脚本规则和 `webView` 规则 |

`BBS_TIER=static|script|webview` 可以手动覆盖。低内存机器即使被认成 RG DS，默认也停在静态档。

## 现在能做的

- 导入阅读书源 JSON（一个对象，或一个数组），在设置意义上启用或停用。
- 在静态档解析 CSS 选择器（标签、`.class`、`#id`、后代、`@text`、`@href`）、`$.a.b[0]`，以及规则末尾的 `##正则##替换`。
- 书库：搜索已启用且本机吃得下的书源，加入书架，记下目录和读到哪一页。本地 TXT 按「第…章」拆进同一书架。
- 阅读：按字号和行距把正文切成页，前后翻页，跳章，加书签。纸色记住 `paper` 或 `night`。
- 换源：用书名到其他书源再搜，按当前章节名接上。净化替换会作用到已经缓存的正文。后续章节可以继续缓存。发现页只跑静态规则。
- 书源里出现 `@js:`、`<js>`、复杂 `{{ }}` 或 `webView` 时，Plus 直接标成这台机不支持。RG DS 的档位会收下这些规则，但这一版还没有接上 QuickJS 和 WebKit，运行时会返回 `engine`，不会假装已经抓到正文。

新建书源在掌机上填名称、网址、搜索、列表、书名和正文。拼音读系统词库，顺序是 `BBS_IME_DICT`、`/data/banana/ime.dict`、`/data/pinyin-loader/ime.dict`、`/usr/share/banana/ime.dict`。这和拼音输入法外挂是同一份 `ime.dict`。没有词库时，网址和规则仍可直接键入。

书库文件用 `library init PATH` 建出来，常用命令是 `import`、`search`、`add`、`read`、`next`、`swap`、`cache`、`explore`、`txt`、`replace`、`style`。联网抓页走系统里的 `curl`。双屏画面仍是预览稿，这些命令才是现在能跑的阅读流程。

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
