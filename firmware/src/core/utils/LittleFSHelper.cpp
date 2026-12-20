#include "LittleFSHelper.h"
#include <ArduinoLog.h>

bool LittleFSHelper::begin() {
    if (!LittleFS.begin()) {
        Log.warningln("LittleFS Mount Failed. Formatting...");
        LittleFS.format();
        if (!LittleFS.begin()) {
            Log.warningln("Failed to mount LittleFS after formatting.");
            return false;
        }
    }
    Log.infoln("LittleFS mounted successfully.");
    return true;
}

void LittleFSHelper::writeFile(const char *path, const char *message) {
    File file = LittleFS.open(path, "w");
    if (!file) {
        Log.warningln("Failed to open file for writing");
        return;
    }
    file.print(message);
    file.close();
    Log.infoln("File written successfully.");
}

void LittleFSHelper::readFile(const char *path) {
    File file = LittleFS.open(path, "r");
    if (!file) {
        Log.warningln("Failed to open file for reading");
        return;
    }
    Log.infoln("Reading file: %s", path);
    while (file.available()) {
        Serial.write(file.read());
    }
    file.close();
}

void LittleFSHelper::deleteFile(const char *path) {
    if (LittleFS.remove(path)) {
        Log.infoln("File deleted successfully.");
    } else {
        Log.warningln("Failed to delete file.");
    }
}

namespace {
    void listFilesWithDepth(const char *dirname, int depth) {
        if (!dirname || dirname[0] != '/') {
            Log.warningln("Path must start with '/'");
            return;
        }
        if (depth > 8) {
            Log.warningln("Max directory recursion depth exceeded at: %s", dirname);
            return;
        }

        File root = LittleFS.open(dirname);
        if (!root || !root.isDirectory()) {
            Log.warningln("Failed to open directory: %s", dirname);
            return;
        }

        bool isRoot = (strcmp(dirname, "/") == 0);
        File file = root.openNextFile();
        while (file) {
            char fullPath[128];
            if (isRoot) {
                snprintf(fullPath, sizeof(fullPath), "/%s", file.name());
            } else {
                snprintf(fullPath, sizeof(fullPath), "%s/%s", dirname, file.name());
            }
            if (file.isDirectory()) {
                Log.infoln("Directory: %s", fullPath);
                listFilesWithDepth(fullPath, depth + 1);
            } else {
                Log.infoln("File: %s, Size: %u", fullPath, static_cast<unsigned int>(file.size()));
            }
            file = root.openNextFile();
        }
    }
} // namespace

void LittleFSHelper::listFilesRecursively(const char *dirname) {
    listFilesWithDepth(dirname, 0);
}
