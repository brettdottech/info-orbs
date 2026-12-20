###########################################################################################################
# This script will automatically be called by PlatformIO during the build process (as pre-action script)
# It is responsible for embedding the correct images/files into the firmware depending
# on the buildflags and config.system.h and config.h defines.
#
# You do NOT need to run it manually
###########################################################################################################

import re, os.path, glob
from os.path import basename, join
from SCons.Script import Import

# Extract macros from the config header file
config_header_path = "firmware/config/config.h"
config_system_header_path = "firmware/config/config.system.h"

# Map macros to directories and their respective files
# The final filename is constructed as "dir + file" so the dir should end with a "/" unless you know what you are doing
embed_map = {
    "USE_CLOCK_NIXIE == NIXIE_NOHOLES": [  # Condition
        ["images/clock/nixie.no-holes/",  # Source directory
         ["0.jpg", "1.jpg", "2.jpg", "3.jpg", "4.jpg", "5.jpg", "6.jpg", "7.jpg", "8.jpg", "9.jpg", "10.jpg",
          "11.jpg"]],  # Files
    ],
    "USE_CLOCK_NIXIE == NIXIE_HOLES": [
        ["images/clock/nixie.holes/",
         ["0.jpg", "1.jpg", "2.jpg", "3.jpg", "4.jpg", "5.jpg", "6.jpg", "7.jpg", "8.jpg", "9.jpg", "10.jpg",
          "11.jpg"]],
    ],
}

Import("env")

board = env.BoardConfig()


#################################################### begin copy ####################################################
# Copied from ~/.platformio/platforms/espressif32/builder/frameworks/_embed_files.py

def embed_files(files, files_type):
    for f in files:
        filename = basename(f) + ".txt.o"
        file_target = env.TxtToBin(join("$BUILD_DIR", filename), f)
        env.Depends("$PIOMAINPROG", file_target)
        env.AppendUnique(PIOBUILDFILES=[env.File(join("$BUILD_DIR", filename))])


mcu = board.get("build.mcu", "esp32")
env.Append(
    BUILDERS=dict(
        TxtToBin=Builder(
            action=env.VerboseAction(
                " ".join(
                    [
                        "riscv32-esp-elf-objcopy"
                        if mcu in ("esp32c3", "esp32c6")
                        else "xtensa-%s-elf-objcopy" % mcu,
                        "--input-target",
                        "binary",
                        "--output-target",
                        "elf32-littleriscv" if mcu in ("esp32c3", "esp32c6") else "elf32-xtensa-le",
                        "--binary-architecture",
                        "riscv" if mcu in ("esp32c3", "esp32c6") else "xtensa",
                        "--rename-section",
                        ".data=.rodata.embedded",
                        "$SOURCE",
                        "$TARGET",
                    ]
                ),
                "Converting $TARGET",
            ),
            suffix=".txt.o",
        )
    )
)


##################################################### end copy #####################################################

# Function to extract macros and their values from a header file
def extract_macros_with_values(file_path):
    macros = {}
    # Regex to match #define statements
    macro_pattern = re.compile(r"^\s*#define\s+(\w+)(?:\s+(.+))?")
    try:
        with open(file_path, "r") as file:
            for line in file:
                # Remove inline comments
                line = line.split("//", 1)[0].strip()
                if not line:  # Skip empty lines after stripping
                    continue
                match = macro_pattern.match(line)
                if match:
                    macro_name = match.group(1)
                    macro_value = match.group(2)
                    if macro_value is not None:
                        # Attempt to parse numeric values
                        try:
                            macro_value = int(macro_value)
                        except ValueError:
                            try:
                                macro_value = float(macro_value)
                            except ValueError:
                                macro_value = macro_value.strip()
                    macros[macro_name] = macro_value
    except FileNotFoundError:
        print(f"Warning: Header file '{file_path}' not found.")
    return macros


def parse_macro_value(value):
    if value is None:
        return None
    value = value.strip()
    try:
        return int(value)
    except ValueError:
        try:
            return float(value)
        except ValueError:
            return value


def extract_cpp_defines(build_flags):
    cpp_defines = {}
    i = 0
    while i < len(build_flags):
        flag = build_flags[i].strip()
        define_expr = None
        if flag == "-D" and i + 1 < len(build_flags):
            define_expr = build_flags[i + 1].strip()
            i += 1
        elif flag.startswith("-D"):
            define_expr = flag[2:].strip()
        if define_expr:
            if "=" in define_expr:
                name, val = define_expr.split("=", 1)
                cpp_defines[name.strip()] = parse_macro_value(val)
            else:
                cpp_defines[define_expr] = None
        i += 1
    return cpp_defines


def action():
    # Extract -D flags from BUILD_FLAGS
    build_flags = env.get("BUILD_FLAGS", [])
    cpp_defines = extract_cpp_defines(build_flags)

    # Extract macros from config.system.h
    header_macros = extract_macros_with_values(config_system_header_path)

    # If config.h exists, extract macros from it and override any existing macros
    if os.path.exists(config_header_path):
        header_macros.update(extract_macros_with_values(config_header_path))

    # Combine all macros
    all_macros = {**header_macros, **cpp_defines}

    # Uncomment for debugging
    # print("Extracted macros with values:", all_macros)

    # Function to evaluate conditions in embed_map
    def evaluate_condition(condition, macros):
        try:
            # Replace undefined identifiers with quoted strings
            condition = re.sub(
                r"\b([A-Za-z_][A-Za-z0-9_]*)\b",
                lambda match: f"'{match.group(1)}'" if match.group(1) not in macros else match.group(1),
                condition,
            )
            return eval(condition, {}, macros)
        except Exception as e:
            print(f"Error evaluating condition '{condition}': {e}")
            return False

    # Determine which files to embed based on conditions in embed_map
    to_embed = []
    for condition, directories in embed_map.items():
        if evaluate_condition(condition, all_macros):
            for directory, files in directories:
                matched_files = []
                for file in files:
                    matched_files.extend(glob.glob(os.path.join(directory, file)))
                to_embed.extend(["../" + mfile for mfile in matched_files])

    # Update the build environment with embedded files
    if len(to_embed) > 0:
        print(f"Embedding files: {to_embed}")
        embed_files(to_embed, "embed_files")
    else:
        print("No files selected for embedding.")


# I would prefer to use
# env.AddPreAction("buildprog", action)
# but that does not work :-(
action()
