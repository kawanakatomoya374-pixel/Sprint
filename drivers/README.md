# drivers: device drivers that can be copied into another system

Each file here is a driver (or a part shared by drivers) written in Sprint that needs **nothing but the hardware window `uio`, the standard library
(`typed`, `str`, `math`) and the other files here**. It does not know about SprintOS: no `ipc`, no `psys`, no file system client. A system that can run Sprint and offers `uio`
can use these files unchanged. `make check-deps` fails the build if a file here imports anything else.

| file | what | the server around it |
|---|---|---|
| `pci.sp` | PCI configuration space and the bus scan (the one copy) | |
| `virtio.sp` | the modern virtio-over-PCI transport: capabilities, status handshake, virtqueues | |
| `blk.sp` | the list of disk drivers (`probe()`) and the Disk contract | `fsd` |
| `ahci.sp` | SATA disks behind an AHCI controller (PCI class 01:06:01) | `fsd` (through `blk`) |
| `uvblk.sp` | virtio-blk (PCI, legacy / transitional interface) | `fsd` (through `blk`) |
| `uata.sp` | ATA disks on the legacy IDE ports (PIO) | `fsd` (through `blk`) |
| `vgpu.sp` | VirtIO-GPU, 2D path and hardware cursor | `gpud` |
| `e1000.sp` | Intel E1000 / E1000E network cards | `netd` |
| `ps2.sp` | the 8042 keyboard and mouse controller | `inputd` |

The servers (`os/user/server/`) are the SprintOS side: the message protocol, interrupt registration (`ipc.irq_register`), shared segments. A driver
never imports `ipc` or `psys`; what it needs from outside (a clock, for instance) is passed in.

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
