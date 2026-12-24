# ---- compressed textures: read from their files and decoded at once ----------
const COMPRESSED_FORMATS = ["DXT1", "DXT3", "DXT5", "BC4", "BC4s", "BC5", "BC5s", "BC6h", "BC6hs", "BC7", "ETC1", "ETC2rgb", "ETC2rgba", "ETC2rgba1", "EACr", "EACrs", "EACrg", "EACrgs", "ASTC4x4", "ASTC5x4", "ASTC5x5",
    "ASTC6x5", "ASTC6x6", "ASTC8x5", "ASTC8x6", "ASTC8x8", "ASTC10x5", "ASTC10x6", "ASTC10x8", "ASTC10x10", "ASTC12x10", "ASTC12x12", "PVR1rgb2", "PVR1rgb4", "PVR1rgba2", "PVR1rgba4"]
const UNREADABLE_FORMATS = ["PVR1rgb2", "PVR1rgb4", "PVR1rgba2", "PVR1rgba4"]
func is_compressed_file(b):
    return false
export class CompressedImageData extends Base:
    let levels = []
    let format = ""
    let fmt = "rgba8"
    func init(self, b):
        fail("not yet")
    func slices(self):
        return [self]
