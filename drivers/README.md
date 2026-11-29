# drivers: device drivers that can be copied into another system

Each file here is a driver (or the list of them) written in Sprint that needs **nothing but the hardware window `uio` and the standard library
(`typed`, `str`)**. It does not know about SprintOS: no `ipc`, no `psys`, no file system client. A system that can run Sprint and offers `uio`
can use these files unchanged. `make check-deps` fails the build if a file here imports anything else.

| file | what |
|---|---|
| `blk.sp` | the list of disk drivers (`probe()`) and the Disk contract (see its header) |
| `ahci.sp` | SATA disks behind an AHCI controller (PCI class 01:06:01) |
| `uvblk.sp` | virtio-blk (PCI, legacy / transitional interface) |
| `uata.sp` | ATA disks on the legacy IDE ports (PIO) |

## The `uio` contract (what the host system provides)

| call | meaning |
|---|---|
| `inb inw inl (port)`, `outb outw outl (port, value)` | x86 port I/O (PCI configuration space through 0xCF8 / 0xCFC; legacy ATA ports) |
| `peek8 peek16 peek32 (addr)`, `poke8 poke16 poke32 poke64 (addr, value)` | memory access at an address the process owns: device registers from `mmio_map`, DMA memory from `dma_alloc`. Volatile and uncached for registers |
| `mmio_map(phys, bytes) -> addr` | map device registers (uncached) |
| `dma_alloc(bytes) -> [segment, address, physical, bytes]` | physically contiguous memory the device can reach, zero-filled, page aligned; `physical` is what goes into descriptors |
| `mem_get(addr, bytes) -> bytes`, `mem_put(addr, bytes)` | copy between a byte array and memory |
| `ata_read(base, ctl, slave, lba, count)`, `ata_write(...)` | bulk PIO transfer helpers of the ATA driver (a fast path; a system may implement them with `inw`/`outw` loops) |

A driver raises `error("IOError", ...)` instead of returning wrong data. Interrupts are not used yet (completion is polled); when they are, `uio` gets an
`irq` call and this table grows with it.
