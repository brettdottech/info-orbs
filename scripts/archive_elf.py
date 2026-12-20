import hashlib
import os
import shutil

Import("env")

MAX_ARCHIVED_ELFS = 15


def archive_elf(source, target, env):
    elf_path = str(target[0])
    if not os.path.isfile(elf_path):
        return

    with open(elf_path, "rb") as f:
        sha16 = hashlib.sha256(f.read()).hexdigest()[:16]

    archive_dir = os.path.join(env["PROJECT_DIR"], "build", "elf_archive")
    os.makedirs(archive_dir, exist_ok=True)

    dest_path = os.path.join(archive_dir, f"{sha16}.elf")
    if not os.path.isfile(dest_path):
        shutil.copy2(elf_path, dest_path)
    else:
        os.utime(dest_path, None)

    print(f"Archived ELF: build/elf_archive/{sha16}.elf")

    # Prune oldest archived ELFs beyond MAX_ARCHIVED_ELFS
    entries = [
        os.path.join(archive_dir, name)
        for name in os.listdir(archive_dir)
        if name.endswith(".elf")
    ]
    if len(entries) > MAX_ARCHIVED_ELFS:
        entries.sort(key=os.path.getmtime, reverse=True)
        for old_path in entries[MAX_ARCHIVED_ELFS:]:
            try:
                os.remove(old_path)
            except OSError:
                pass


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", archive_elf)
