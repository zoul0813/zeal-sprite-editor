"""Read root files from disposable ZealFS v2 test images."""
from struct import unpack_from


def read_files(path, extensions):
    image = path.read_bytes()
    assert image[510:512] == b"\x55\xaa" and image[450] == ord("Z"), "expected a ZealFS TF image"
    base = unpack_from("<I", image, 454)[0] * 512
    assert image[base:base + 2] == b"Z\x02", "expected ZealFS v2"
    bitmap_size, _, shift = unpack_from("<HHB", image, base + 2)
    assert 1 <= shift <= 8, "expected a 16-bit FAT"
    cluster_size = 256 << shift
    fat = base + cluster_size
    root = base + ((bitmap_size + 7 + 31) & ~31)
    assert root < fat

    files = {}
    for entry in range(root, fat, 32):
        flags, name_bytes, cluster, size = unpack_from("<B16sHI", image, entry)
        if not flags & 128 or flags & 1:
            continue
        name = name_bytes.split(b"\0", 1)[0].decode("ascii")
        if "." + name.rsplit(".", 1)[-1] not in extensions:
            continue
        data = bytearray()
        visited = set()
        while size:
            assert cluster and cluster not in visited, f"invalid cluster chain for {name}"
            visited.add(cluster)
            offset = base + cluster * cluster_size
            length = min(size, cluster_size)
            assert offset + length <= len(image), f"truncated cluster for {name}"
            data.extend(image[offset:offset + length])
            size -= length
            cluster = unpack_from("<H", image, fat + 2 * cluster)[0]
        files[name] = bytes(data)
    return files
