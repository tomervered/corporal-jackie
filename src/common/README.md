# common — Shared basics

App identity and folders, per-layer logging categories, the crash-report skeleton, and dependency version info. Every layer may use it; it depends on no layer.

- `Common.h` holds the Qt and standard includes nearly every file needs, plus the short text marks (`u"text"_s`, `"text"_L1`). Other headers include it; add only rarely used headers by hand.
- `Property.h` writes a plain QML property in one line: `CJ_VALUE` (read only), `CJ_PROPERTY` (with a setter), `CJ_CONSTANT` (never changes). `Preferences.h` has the same for a saved setting: `CJ_SETTING` and `CJ_CHOICE`.
