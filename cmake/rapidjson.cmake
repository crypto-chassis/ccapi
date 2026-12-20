# Single source of truth for the RapidJSON dependency.
#
# Pinned to the upstream commit that removed GenericStringRef's non-compiling
# copy-assignment operator (Tencent/rapidjson#718). RapidJSON v1.1.0 still
# assigns to the const member `length` in that operator, which GCC 15+ rejects
# with -Wtemplate-body (enabled by default).
set(CCAPI_RAPIDJSON_VERSION "3b2441b87f99ab65f37b141a7b548ebadb607b96")
set(CCAPI_RAPIDJSON_URL
    "https://github.com/Tencent/rapidjson/archive/${CCAPI_RAPIDJSON_VERSION}.tar.gz"
)
