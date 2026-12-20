// SDL video driver choice. ROCKNIX runs the device under Wayland (DISPLAYSERVER=wl) or KMS/DRM; the
// runtime takes the driver from NFS_VIDEO_DRIVER and defaults to kmsdrm. Task 5 tests the other one.
#ifndef NFS_VIDEO_DRIVER_H
#define NFS_VIDEO_DRIVER_H

inline const char* resolve_video_driver(const char* env_value) {
    return (env_value && *env_value) ? env_value : "kmsdrm";
}

#endif /* NFS_VIDEO_DRIVER_H */
