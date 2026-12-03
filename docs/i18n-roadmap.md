# 语言支持待办 / Language support roadmap

[简体中文](../README.md) · [English](../README.en.md)

这份清单将三件事分开验收：**应用界面语言**、**截图 OCR 语言**、**离线翻译方向**。界面能显示某种语言，并不意味着能识别或翻译该语言。

This checklist tracks **interface locales**, **OCR languages**, and **offline translation directions** separately. A localized interface does not imply OCR or translation support for that language.

| 范围 / Area | 已有 / Today | 下一步 / Next |
| --- | --- | --- |
| 界面 / Interface | 简体中文 / Simplified Chinese | 英文界面；之后按贡献与需求扩展 / English first; add locales as demand and contributors justify them |
| OCR | `eng`、`chi_sim` | 按需安装识别语言包 / Install additional recognition packs on demand |
| 离线翻译 / Offline translation | `en → zh-Hans`、`zh-Hans → en` | 每个方向分别验证 / Validate each direction independently |

## 1. 界面国际化 / Interface localization

- [ ] 将 QML 和 C++ 的用户可见文案分别迁移到 `qsTr()` 和 Qt 翻译接口；使用 Qt Linguist / `lupdate` / `lrelease` 维护并打包英文 `.qm`。覆盖设置、蒙版、剪贴板窗口、下载、错误、无障碍描述和原生快捷键提示。 / Move user-facing strings onto Qt translation catalogs and ship English resources for each app surface.
- [ ] 添加独立的界面语言设置：跟随系统、简体中文、English。界面语言不修改 OCR 语言、翻译目标或用户已有快捷键。不支持的系统语言应有明确的回退策略。 / Add System, Simplified Chinese, and English choices without changing OCR, translation preferences, or shortcuts.
- [ ] 将 OCR、网络下载和引擎失败改成稳定的错误代码与可格式化参数；本地化由界面完成，不依赖判断中文文案是否含有「失败」等字样。 / Return structured errors; presentation and styling must not depend on matching translated strings.
- [ ] 在 Linux 和 Windows 验证切换与持久化；检查英文长文案、键盘焦点和小窗口布局。 / Verify locale switching, persistence, text expansion, keyboard focus, and compact windows on both platforms.

**验收 / Acceptance:** 英文用户能从首次启动完成模型下载、框选和剪贴板翻译，不必先懂中文。 / An English-speaking user can complete setup and translate both screen and clipboard text without reading Chinese.

## 2. OCR 与双向翻译 / OCR and bidirectional translation

- [ ] 建立语言能力目录：区分 OCR 包和翻译模型，显示安装状态，按实际可用方向生成界面选项。保留现有中英配置与缓存。 / Drive language choices from installed OCR packs and available translation directions, keeping existing Chinese–English settings and caches compatible.
- [ ] 给 OCR 单独提供识别语言选项。先支持手动选择；只有验证混排、小字可靠后，再考虑自动判断。 / Expose recognition language independently. Start with explicit choices; evaluate automatic detection on small text and mixed scripts before enabling it.
- [ ] 先评估日语、韩语，再考虑西班牙语等语言。为每种语言分别验证 OCR，并独立评估与英语、简体中文的每个翻译方向；不把单方向模型标成「互译」。 / Start by evaluating Japanese and Korean, then consider languages such as Spanish. Check OCR and each direction to and from English or Simplified Chinese separately before claiming bidirectional support.
- [ ] 为新增模型记录来源、版本、许可证、SHA-256 与下载大小，允许按需下载及离线导入。首版优先验证直译模型；不把经英语中转的译文静默当作直译。 / Pin provenance, licenses, checksums, and sizes; support optional downloads and offline import. Prefer direct models and do not silently substitute pivot translation.
- [ ] 对每个候选方向使用同一批截图和剪贴板样本，检查正文保留、原位坐标、混合语言、术语与标点；记录双向质量、速度和峰值内存。 / Compare both directions on a shared test set, checking layout, mixed languages, technical terms, punctuation, speed, and peak memory.

**验收 / Acceptance:** 新增方向可在断网时从剪贴板运行；若声明支持截图翻译，还须通过对应 OCR 测试。模型缺失应给出安装入口，而不是静默改用在线服务。 / A new direction works offline from the clipboard; screen support also requires passing OCR tests. Missing packs should offer setup, never silently switch to an online service.
