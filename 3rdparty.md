# Third-party software

The one register of the code in this repository that was not written for it, as a git submodule
or as a copy, and of the third-party software its tools install. Each keeps its own licence and
notices; the project's own code is under the Apache License 2.0 ([LICENSE](LICENSE)).

## In the repository

| Path | What | Source and version | Licence | How it is used |
|---|---|---|---|---|
| `target/zynq-boot/src/3rdparty/embeddedsw` | Xilinx's embedded software: the Zynq-7000's BSP and driver headers | [Xilinx/embeddedsw](https://github.com/Xilinx/embeddedsw), a shallow git submodule pinned to the tag `xilinx_v2025.2`, commit `145cea8fcf98268c8b163f732c181f008e887e53`, the release of Vivado 2025.2; unchanged | MIT for the files used (each says `SPDX-License-Identifier: MIT`); other parts of that repository have their own licences, see its `license.txt` | Headers only, for the boot loader (`target/zynq-boot/Makefile`): `xil_types.h`, `xil_io.h`, `xparameters_ps.h`, `xreg_cortexa9.h`, `xl2cc.h`, `xtime_l.h` and the `*_hw.h` of the `uartps`, `devcfg`, `qspips`, `wdtps` and `gpiops` drivers. None of its code is compiled. |
| [target/zynq-boot/src/3rdparty/tinyprintf](target/zynq-boot/src/3rdparty/tinyprintf) | Kustaa Nyholm's tiny printf (`printf.c`, `printf.h`) | A copy, unchanged, from [mit-bsd-lgpl-printf.zip](http://www.sparetimelabs.com/tinyprintf/mit-bsd-lgpl-printf.zip) of the [tinyprintf page](http://www.sparetimelabs.com/tinyprintf/tinyprintf.html), files dated 2021-02-08. SHA-256: the archive `0cb25314e51deb18b68d0e2a5854cdd54a92b83587b6e1b8237ed258831235b4`, `printf.c` `77b5e1acce925ea9db45094fbec694a279c23cd3258c695f85c0b7355f75091b`, `printf.h` `e18f4bc6dda704a10b313c0a1a2a850b67cc73355c0079795bf36d1fbc47d7f6` | MIT, BSD 2-clause or LGPL 2.1 at the licensee's choice (in both files); used here under MIT | Compiled into the boot loader with `PRINTF_LONG_SUPPORT`: its formatter behind the loader's own `printf` (`src/drivers/uart.c`) |

Every third-party library, header or other code the project starts to use from its repository is
entered in this table in the same change. Moving a submodule's pin is a change of its own, with
its row here updated.

## Python packages

Not stored here: installed by pip into the project's environment, `.venv`, from
[requirements.txt](requirements.txt) (`make venv`):

| Package | Source | Licence (package metadata) | Used for |
|---|---|---|---|
| PyYAML | PyPI | MIT | `bootgen.py`'s layout files |

## Not in the repository

Software used from outside the repository (the ARM cross compiler, newlib's headers, `tclsh`) is
not stored here either: it is in [ZeSDR-builder](https://github.com/ZeSDR/ZeSDR-builder)'s
container image, Arm GNU Toolchain 15.2.rel1 for `arm-none-eabi` and Ubuntu's `tcl`, which
`make boot` runs in; that repository's register lists them.
