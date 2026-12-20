// Case-insensitive resolution of guest (Windows-style) paths below a host directory.
// The game uses mixed-case paths with backslashes (GLOBAL\Cars\CAR.BIN); ext4 and FAT are case-sensitive or
// case-preserving, so each component is matched against the directory entries.
#ifndef NFS_GUEST_PATH_H
#define NFS_GUEST_PATH_H

#include <optional>
#include <string>

// Returns the host path of guest_path under root, or nullopt when a component is missing or the path tries
// to leave root (".."). A missing file logs one line to stderr.
std::optional<std::string> resolve_guest_path(const std::string& root, const std::string& guest_path);

#endif /* NFS_GUEST_PATH_H */
