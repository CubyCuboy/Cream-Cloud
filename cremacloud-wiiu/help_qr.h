#pragma once
#include "help_catalog.h"
#include "third_party/qrcodegen.h"
/* Technical prompts are short curated local text, never account data.
 * UTF-8 ECI makes accents round-trip without guessing the byte encoding. */
enum { CC_HELP_QR_MAX_VERSION=14, CC_HELP_QR_MAX_BYTES=350,
       CC_HELP_QR_TARGET=336, CC_HELP_QR_QUIET=4,
       CC_HELP_QR_BUFFER=qrcodegen_BUFFER_LEN_FOR_VERSION(CC_HELP_QR_MAX_VERSION) };
static CcTextId cc_help_qr_prompt(unsigned article){
    switch(article){
        case 1:return CC_TX_HELP_QR_0;case 2:return CC_TX_HELP_QR_1;
        case 16:return CC_TX_HELP_QR_15;case 17:return CC_TX_HELP_QR_16;
        case 18:return CC_TX_HELP_QR_17;case 19:return CC_TX_HELP_QR_18;
        default:return CC_TX_EMPTY;
    }
}
static bool cc_help_qr_available(unsigned article){return cc_help_qr_prompt(article)!=CC_TX_EMPTY;}
static bool cc_help_qr_encode(const char *prompt,uint8_t qr[CC_HELP_QR_BUFFER]){
    const size_t bytes=prompt?strlen(prompt):0;if(!bytes||bytes>CC_HELP_QR_MAX_BYTES)return false;
    uint8_t scratch[CC_HELP_QR_BUFFER],eci[3],data[CC_HELP_QR_MAX_BYTES];
    const struct qrcodegen_Segment segments[]={qrcodegen_makeEci(26,eci),qrcodegen_makeBytes((const uint8_t*)prompt,bytes,data)};
    return qrcodegen_encodeSegmentsAdvanced(segments,2,qrcodegen_Ecc_MEDIUM,1,CC_HELP_QR_MAX_VERSION,qrcodegen_Mask_AUTO,true,scratch,qr);
}
static int cc_help_qr_scale(const uint8_t qr[CC_HELP_QR_BUFFER]){
    const int modules=qrcodegen_getSize(qr);return modules>0?CC_HELP_QR_TARGET/(modules+2*CC_HELP_QR_QUIET):0;
}
