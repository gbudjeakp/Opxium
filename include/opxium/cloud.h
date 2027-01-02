#ifndef OPXIUM_CLOUD_H
#define OPXIUM_CLOUD_H

#include "save.h"

// The same saves on all of a player's computers. The engine does the comparing; where the files go is
// behind two functions: a store's own (Steam, for which you need its SDK), a server of yours, or a
// folder that another program keeps the same everywhere (iCloud Drive, Dropbox, a network disk).
//
//   OPXCloud cloud = opx_cloud_folder("/Users/ana/Dropbox/MyGame");
//   opx_cloud_sync(&engine->project, &cloud, "slot1");       // at the start, and after writing the slot
//
// The newer of the two wins. A save knows when it was written only after opx_save_describe, so use that.

typedef struct {
    // The whole file, which the engine frees with free(); NULL if there is none. *failed: could not be asked
    char* (*read)(void* data, const char* name, size_t* size, bool* failed);
    bool  (*write)(void* data, const char* name, const char* text, size_t size);
    void* data;
    char  folder[OPX_PATH_MAX];   // for opx_cloud_folder
} OPXCloud;

typedef enum {
    OPX_CLOUD_SAME,        // nothing to do
    OPX_CLOUD_SENT,        // this computer's was newer
    OPX_CLOUD_RECEIVED,    // the cloud's was newer: load the slot again
    OPX_CLOUD_FAILED,      // not reached, or not written; nothing was lost
} OPXCloudResult;

OPXCloud       opx_cloud_folder(const char* path);
OPXCloudResult opx_cloud_sync(const OPXProject* project, const OPXCloud* cloud, const char* slot);

#endif // OPXIUM_CLOUD_H
