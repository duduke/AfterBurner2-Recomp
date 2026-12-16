"""Use the bundled illustrations when rebuilding custom stage packs."""
from shutil import copyfile


def stage_sprite(bundled, output, name, write_png, fallback, *args, **kwargs):
    """Keep the procedural drawing as a fallback for a missing source PNG."""
    source = bundled / name
    target = output / name
    if not source.is_file():
        write_png(target, *fallback(*args, **kwargs))
    elif source.resolve() != target.resolve():
        target.parent.mkdir(parents=True, exist_ok=True)
        copyfile(source, target)
        for pose in source.parent.glob(source.stem + '-[012]*.png'):
            copyfile(pose, target.parent / pose.name)
