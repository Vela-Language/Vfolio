# Third-party notices

## PDFium (pdfium.dll)

- File: `third_party/pdfium/bin/pdfium.dll`, copied into `dist/`
- Origin: PDFium shared library found locally at `C:\Program Files\NetSpot\pdfium_x64.dll` (13,886,728 bytes)
- Usage: dynamic loading at runtime through PDFium's stable C API (`FPDF_*`), see `native/vfolio_pdf.c`
- License: BSD-3-Clause / Chromium-style license; full text in `third_party/pdfium/LICENSE.txt`
- Headers: `third_party/pdfium/include/fpdfview.h` from https://cdn.jsdelivr.net/gh/chromium/pdfium@main/public/fpdfview.h
- Homepage: https://pdfium.googlesource.com/pdfium/

## Vela runtime (python315.dll)

- File: `native/python315.dll` (also copied to `dist/`)
- Origin: Vela 2.0 clean-room CPython 3.15 C ABI compatibility layer built from the Vela-Lang project's `vela/cabi_runtime.c`.
- License: Vela-Lang is Apache-2.0 (see `I:\Project\Vela-Lang\LICENSE`).
- Not CPython; it does not require an external Python installation. Used by Vela's `_cabi` module to load `vfolio_pdf.pyd`.

## Vela compiler/runtime

- Vela project: https://github.com/Vela-Language/Vela-Lang (Apache-2.0).
- `vfolio.exe` and `vfolio_cli.exe` are boxed Vela builds (`vela build vfolio.vl --boxed`).
- Apache-2.0 full text: `third_party/vela/LICENSE.txt` (installed as `LICENSE-VELA-APACHE2.txt`).

## NSIS 3.10 (build toolchain only)

- Directory: `third_party/nsis/` (portable NSIS 3.10 used by `build_installer.ps1` to produce `dist/Vfolio-Setup-<version>.exe`; not bundled into the installed app).
- License: zlib/libpng license; see `third_party/nsis/COPYING`.
- Source: https://nsis.sourceforge.io/

## Project license

- Vfolio source and binaries in this repository: GPLv3; see `LICENSE`.
