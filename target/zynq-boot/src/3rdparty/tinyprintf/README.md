# tinyprintf

Kustaa Nyholm's tiny printf for embedded systems: `printf.c` and `printf.h`, unchanged, from the
[tinyprintf page](http://www.sparetimelabs.com/tinyprintf/tinyprintf.html).

| | |
|---|---|
| Archive | [mit-bsd-lgpl-printf.zip](http://www.sparetimelabs.com/tinyprintf/mit-bsd-lgpl-printf.zip), files dated 2021-02-08 |
| Archive SHA-256 | `0cb25314e51deb18b68d0e2a5854cdd54a92b83587b6e1b8237ed258831235b4` |
| `printf.c` SHA-256 | `77b5e1acce925ea9db45094fbec694a279c23cd3258c695f85c0b7355f75091b` |
| `printf.h` SHA-256 | `e18f4bc6dda704a10b313c0a1a2a850b67cc73355c0079795bf36d1fbc47d7f6` |
| Licence | MIT, BSD 2-clause or LGPL 2.1, at the user's choice (in both files); used here under the **MIT** licence |

Formats: `%d %u %c %s %x %X %%`, field width and zero padding; with `PRINTF_LONG_SUPPORT`
(defined by the boot loader's Makefile) also the `l` modifier, which the C99 format macros of
`uint32_t` (`PRIx32` is `"lx"` with this compiler) need. No floating point at all. The boot
loader calls it through its own `printf` (`src/drivers/uart.c`), declared as the standard function.
