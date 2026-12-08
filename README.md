# zynq-boot

zynq-boot is a bare-metal first-stage boot loader for Zynq-7000 boards, in C, started by the
BootROM from the QSPI flash or, as `BOOT.BIN` on a microSD card's first FAT32 partition, from the
card: one image boots from either. It initialises the processing system from the design's
`ps7_init.tcl`, loads the bitstream through the PCAP and Linux by DMA (the PCAP's from the
flash, the SD controller's from a card) and hands over to the kernel, without
U-Boot or Xilinx's FSBL. With nothing behind it in the flash it idles within
milliseconds of a reset, ready for JTAG work. It keeps an alive marker in on-chip memory, blinks
its errors on the board's LED, and has a diagnostics build that tests the board's memory and
flash.

Beside it is `bootgen.py`, which builds the image around the loader in Xilinx's partition
format, for the flash and a card alike, with an MD5 of every partition. Its boards are the MicroPhase AntSDR E200 and OpenSourceSDRLab's PlutoSky R2.
[ZeSDR](https://zesdr.org), the Ethernet SDR on both boards, has zynq-boot as a
submodule and shows it at work on a whole boot chain, from its gateware to Linux.

zynq-boot is run by [Bitqan Systems Design](https://bitqan.ae), an electronics, hardware
security and embedded engineering design firm in Abu Dhabi, United Arab Emirates.

## Build

On Ubuntu, from the repository's root, with its submodule (a shallow clone, as in the example
below). The loader is compiled in [ZeSDR-builder](https://github.com/ZeSDR/ZeSDR-builder)'s
container image, which holds Arm's `arm-none-eabi` toolchain and `tclsh`: `make boot` runs in it
with podman, and the computer needs neither.

```sh
make depend                         # podman and Python's venv, with sudo apt
make venv                           # the Python environment .venv, with bootgen.py
source .venv/bin/activate
make boot BOARD=antsdr-e200 PS7_INIT=<ps7_init.tcl>   # the loader, build/boot/boot.bin
```

`BOARD` names the board, a description in `target/zynq-boot/boards/` (`antsdr-e200`,
`plutosky-r2`); there is no default. `PS7_INIT` names the `ps7_init.tcl` that Vivado wrote with
the design's processing system.

## With ZeSDR's gateware

The loader has no processing system's settings of its own: they come from the design it boots.
[ZeSDR-gateware](https://github.com/ZeSDR/ZeSDR-gateware), ZeSDR's gateware, publishes a
release for each board on ZeSDR's [FPGA Bitstreams](https://zesdr.org/bitstreams.html) page,
`zesdr-gateware-<board>-<version>.tar.bz2` with its `SHA256SUMS`. Its `bitstream/` holds the two
files this repository needs from a design and does not have:

- `ps7_init.tcl`, the processing system's settings as Vivado wrote them: its clocks, its DDR and
  its pins. `make boot` converts it with `tcl/ps7_init_to_c.tcl` into the header
  `ps7_init_data.h` in `build/boot`, which the loader compiles in and replays as it starts. The
  build is redone when the file or its contents change.
- `zesdr.bit`, the bitstream, which `bootgen.py` puts behind the loader in the flash image. The
  loader loads it into the programmable logic through the PCAP.

A boot image from scratch for the AntSDR E200, the loader and a bitstream alone, which boots,
configures the logic and idles. For the PlutoSky R2, download
`zesdr-gateware-plutosky_r2-0.1.tar.bz2` and give `BOARD=plutosky-r2`.

```sh
# The sources and their tools, once
git clone --depth 1 --recurse-submodules --shallow-submodules https://github.com/ZeSDR/zynq-boot.git
cd zynq-boot
make depend                         # podman and Python's venv, with sudo apt
make venv
source .venv/bin/activate

# The gateware release, checked against its SHA256SUMS
curl -fLO https://zesdr.org/dl/bitstreams/zesdr-gateware-antsdr_e200-0.1.tar.bz2
curl -fLO https://zesdr.org/dl/bitstreams/SHA256SUMS
sha256sum -c --ignore-missing SHA256SUMS
tar -xjf zesdr-gateware-antsdr_e200-0.1.tar.bz2

# The loader, with the design's processing system: build/boot/boot.bin
make boot BOARD=antsdr-e200 PS7_INIT=zesdr-gateware-antsdr_e200-0.1/bitstream/ps7_init.tcl

# The boot image, the loader and the bitstream: build/BOOT.BIN
cat > zesdr.yaml <<EOF
fsbl: build/boot/boot.bin
bitstream: zesdr-gateware-antsdr_e200-0.1/bitstream/zesdr.bit
EOF
bootgen.py build zesdr.yaml -o build/BOOT.BIN
```

`bootgen.py` prints the image's partitions: the loader, then the bitstream, and "no kernel: the
loader configures the PL and idles". Copied as `BOOT.BIN` to a microSD card's first FAT32
partition, the image boots from the card; the same file boots from the QSPI flash.

[ZeSDR](https://github.com/ZeSDR/ZeSDR) does the same with each board's release, and adds
Linux, its device tree and its root file system to the image.

## Layout

| Path | What it holds |
|---|---|
| `target/zynq-boot/` | The loader: its sources, the board descriptions, the `ps7_init.tcl` converter, its Makefile; Xilinx's embeddedsw headers as a submodule. |
| `host/bootgen/` | `bootgen.py`, the flash image. |

## Make targets

| Target | Does |
|---|---|
| `make depend` | Installs the Ubuntu packages this computer needs that are missing (podman and Python's venv), with `sudo apt install`. |
| `make venv` | Creates or updates the Python environment `.venv`, with `bootgen.py` on its `PATH`. |
| `make boot BOARD=<board> PS7_INIT=<file>` | Builds, in the builder image (`BUILDER_IMAGE`), the loader for the board (`antsdr-e200`, `plutosky-r2`; refused without one) and the design into `build/boot`; `DIAG=1` the diagnostics build into `build/boot-diag`. |
| `make clean` | Deletes `build/`. |

## Licence

Apache License 2.0, see [LICENSE](LICENSE). Third-party code keeps its own terms; the
third-party code this repository uses is listed in [3rdparty.md](3rdparty.md).

This project was developed with the help of Anthropic's Claude Code.
