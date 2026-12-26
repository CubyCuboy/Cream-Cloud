/* Strict Wii U portion of the authenticated common catalog. Other platform
 * payloads remain signed bytes but Wii U never interprets their assets. */
static bool manifest_wiiu_catalog(const cJSON *list){
    static const char *const fields[]={"tag_name","draft","prerelease","body","assets"};
    static const char *const asset_fields[]={"name","size","digest","browser_download_url"};
    if(!cJSON_IsArray(list)||cJSON_GetArraySize(list)>CC_MANIFEST_MAX_RELEASES)return false;
    const cJSON *release;
    cJSON_ArrayForEach(release,list){
        Version v;UpdateOffer match;
        if(!cc_manifest_exact(release,fields,5)||!stable_version(release,&v)||
           !cc_manifest_string(release,"body")||!unique_stable_tag(list,json_text(release,"tag_name"))||!release_asset(release,&match))return false;
        const cJSON *assets=cJSON_GetObjectItemCaseSensitive(release,"assets"),*asset;
        if(!cJSON_IsArray(assets)||cJSON_GetArraySize(assets)<1||cJSON_GetArraySize(assets)>16)return false;
        cJSON_ArrayForEach(asset,assets){
            const char *name=cc_manifest_string(asset,"name"),*digest=cc_manifest_string(asset,"digest"),*url=cc_manifest_string(asset,"browser_download_url");
            unsigned char hash[32];
            if(!cc_manifest_exact(asset,asset_fields,4)||!name||!*name||strlen(name)>255||!digest||!parse_digest(digest,hash)||
               !url||strlen(url)>1024||strncmp(url,UPDATE_ASSETS,strlen(UPDATE_ASSETS))||
               !cc_manifest_integer(asset,"size",1,9007199254740991ULL,NULL))return false;
        }
    }
    return true;
}
