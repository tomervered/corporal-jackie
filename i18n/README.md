# The app's words

One JSON file per language, `<code>.json`: the English text as it stands in the source, then the words for it. The app reads the picked language's file once (`src/app/Languages.h`); there is nothing to compile.

```json
"Install": "Installieren",
"%1 of %2": "%1 von %2",
"%n episode(s)": ["%n Folge", "%n Folgen"]
```

- `%1`, `%2` stand for a name or a number and have to be in the translation too, in any order.
- A text with `%n` has a list: the forms for one and for more, and in Russian for 1, 2 to 4, and 5 or more. `en.json` holds only these.
- Keep it as short as the English where you can: it stands on buttons.

**The translations were written by a machine and not checked by speakers of the languages.** A correction is a change to one line.

## A new text in the app

Mark it in the source, as one plain string: `qsTr("...")` in QML and JavaScript, `tr("...")` in a QObject, `cj::words("...")` elsewhere in C++, and `QT_TR_NOOP("...")` for one that is translated later where it is shown. Then add it to every file here. `tst_languages` reads the source and names every text without its words, and every word no longer used.

## A new language

Add `<code>.json`, its line in `kLanguages` (`src/app/Languages.cpp`), its plural rule in `JsonTranslator::pluralForm`, and its code in `tst_languages`. A language that reads from the right also goes into `Languages::readsRightToLeft`.
