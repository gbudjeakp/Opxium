#ifndef OPXIUM_TILED_XML_H
#define OPXIUM_TILED_XML_H

struct cJSON;

// Tiled's own XML files (.tmx maps and .tsx tilesets) as the JSON that Tiled writes for the same map, so
// that there is one reader for both. NULL if it is not such a file. Free it with cJSON_Delete.
struct cJSON* opx_tiled_from_xml(const char* text);

#endif
