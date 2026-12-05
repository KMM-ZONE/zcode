<p align="center"><img src="docs/images/z-code.png" width="120" alt="zCode"></p>

<h1 align="center">zCode</h1>
<p align="center"><b>Encrypted, PIN-protected, expiring circular codes.</b><br>
Developed by <a href="https://kmm.zone">KMM-ZONE</a> · <a href="https://kmm.zone/zcode">kmm.zone/zcode</a></p>

A zCode holds up to 3,400 bytes, encrypted under your app secret, optionally protected by a PIN, optionally expiring.
It can be scanned from the side, rotated, or off-centre, and it can be styled: colors, gradients, rounded modules and a
logo in the middle.

## What it looks like

<table>
<tr>
<td align="center"><img src="docs/images/standard.png" width="150"><br><sub>Standard</sub></td>
<td align="center"><img src="docs/images/solid-color.png" width="150"><br><sub>Solid color</sub></td>
<td align="center"><img src="docs/images/linear-gradient.png" width="150"><br><sub>Linear gradient</sub></td>
<td align="center"><img src="docs/images/radial-gradient.png" width="150"><br><sub>Radial gradient</sub></td>
<td align="center"><img src="docs/images/center-image.png" width="150"><br><sub>Logo</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/images/rounded.png" width="150"><br><sub>Rounded</sub></td>
<td align="center"><img src="docs/images/dots.png" width="150"><br><sub>Dots</sub></td>
<td align="center"><img src="docs/images/permanent-pin.png" width="150"><br><sub>Permanent + PIN</sub></td>
<td align="center"><img src="docs/images/temporary-pin.png" width="150"><br><sub>Temporary + PIN</sub></td>
<td align="center"><img src="docs/images/everything.png" width="150"><br><sub>Everything</sub></td>
</tr>
</table>

## Packages

| Package                            | For                                          | Install                       |
| ---------------------------------- | -------------------------------------------- | ----------------------------- |
| [`zcode`](packages/flutter)        | Flutter: Android, iOS, macOS, Linux, Windows | `flutter pub add zcode`       |
| [`@kmm-zone/zcode`](packages/node) | Node.js, Deno, Bun and browsers              | `npm install @kmm-zone/zcode` |

More languages are on the way. Each lives in its own folder under `packages/`. Both packages share a version and are
released together.

## About this repository

The packages here are thin, friendly wrappers around the zCode engine, which ships inside them as prebuilt binaries.

```
packages/flutter/   the Flutter package
packages/node/      the Node.js package
docs/images/        the pictures used in the READMEs
scripts/            test-version.sh (set or verify versions) and test-packages.sh (checks before publishing)
```

Releases are published by pushing a version tag (`v2.0.0`), which releases both packages; see `.github/workflows/pipeline.yml`.
Set the version with `scripts/test-version.sh --v=X.Y.Z`.

## License

See [LICENSE](LICENSE).

---

<sub>Developed by [KMM-ZONE](https://kmm.zone) · zCode: [kmm.zone/zcode](https://kmm.zone/zcode)</sub>
