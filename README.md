# Cutefish Spotlight

Search applications, settings and files on Cutefish. Type a sum and it answers. Type a unit conversion and it answers that too. Type a site and it opens in the browser.

The panel is a frosted card, centered on the screen. A magnifying glass sits beside the field, and each result shows an icon, a name and a short line under it. A click on the menu-bar icon opens and closes it. The first launch stays hidden and adds itself to the menu bar. After that, `--toggle` or a second launch shows the panel.

![Spotlight open](docs/spotlight.png)

Super+Space does the same thing when the session offers `org.cutefish.Shortcuts1` and that combination is free. The binding is a custom shortcut named Spotlight. Change or remove it in Settings, under Shortcuts, in Custom Shortcuts. Without the shortcuts service, the menu-bar icon still opens the panel.

This package sits next to the Cutefish you already have. It does not replace the compositor.

## Search

- Applications from the menu, and `.app` bundles in `~/Applications` and `/Applications`
- Cutefish settings pages, opened with `cutefish-settings -m`
- Files in your home directory, by name, four levels deep, up to 20,000 names

An empty field lists the first applications. Arrow keys move the selection. Enter opens the selected row. Escape closes the panel.

## Calculator

The calculator is already in the panel. Type an expression and the answer is the first row. Enter copies it and closes the panel.

```
2+2
6*7
6×7
(2+3)*4
2^3
2,5*2
```

It accepts `+`, `-`, `*`, `/`, `%`, `^`, parentheses, decimals, a comma as the decimal mark, and the signs `×` and `÷`.

## Unit conversion

Write the value, the unit, `to` (or `in`, `em`, `para`), and the target unit.

```
100 c to f
10 km to mi
5 kg to lb
1 gb to mb
```

Temperature covers C, F and K. Length covers mm, cm, m, km, in, ft, yd and mi. Mass covers g, kg, oz and lb. Data uses powers of 1024: KB, MB, GB and TB. Enter copies the result.

## Web

A site is the first row. Enter opens it in the default browser.

```
example.com
https://example.com/docs
```

A name, a colon and some text opens that site with the text:

```
google: cutefish
grok: explain this
chatgpt: explain this
claude: explain this
deepseek: explain this
qwen: explain this
gemini: explain this
```

Google opens the results page. ChatGPT sends the message. Grok fills the message and asks before sending. Claude and DeepSeek keep the text in the link and ask you to sign in. Qwen and Gemini open with the text in the link; the page sends it only when that link is enough.

## Download

The latest release is <https://github.com/mmlo/cutefish-spotlight/releases/latest>. GitHub Actions builds the Debian and Arch Linux packages into that one release.

```sh
curl -fsSL https://raw.githubusercontent.com/mmlo/cutefish-spotlight/main/install.sh | sudo bash
```

The script reads `/etc/os-release`, downloads the matching package from the newest version release, and installs it. Packages are built for x86_64.

The Debian package depends on `cutefish-toolkit`, `cutefish-settings`, and `xdg-utils`. The installer adds the Cutefish Debian repository when that source is missing. The Arch package depends only on `xdg-utils`. On Arch, install `cutefish-toolkit` and `cutefish-settings` from source before running the script.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build --output-on-failure
```

## Credits

mmlo — https://github.com/mmlo/cutefish-spotlight

## License

BSD-3-Clause. See `LICENSE`.
