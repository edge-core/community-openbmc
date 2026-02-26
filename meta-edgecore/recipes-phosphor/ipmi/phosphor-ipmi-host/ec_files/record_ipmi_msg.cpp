#include <ipmid/handler.hpp>
#include <ipmid/message.hpp>
#include <ipmid/api-types.hpp>
#include <ipmid/api.h>
#include <string>
#include <ctime>
#include <iostream>
#include <fstream>
#include <sys/sysinfo.h>
#include <phosphor-logging/elog-errors.hpp>
#include <phosphor-logging/log.hpp>

#include "record_ipmi_msg.hpp"

using namespace phosphor::logging;

#define MAX_RECORD_DEFAULT     5000
#define REMAIN_LINES_DEFAULT   1000
#define BUFF_MAX_ALLOC          128
#define HEXDUMP_COLS 		16
#define DELETE_PATTERN		"+++++"
#define END_PATTERN		"======="

const char* IPMI_DEBUG_FILE = "/edgecore/ipmiDebug";
const char* IPMI_PKT_FILE = "/tmp/ipmiIO";
const char* IPMI_NET_CMD_DESC_FILE = "/usr/share/ipmi-providers/host-ipmid-whitelist.conf";
int  MaxRecord = MAX_RECORD_DEFAULT;
int  RemainLines = REMAIN_LINES_DEFAULT;
int  ShowAscii = 0;
int  ShowDesc = 0;
int  ShowParsing = 0;
std::string BlackList;
std::string WhiteList;

typedef struct _conf_value_s {
    const char *token;
    int  *value;
} _conf_value_t;

_conf_value_t conf_val[] = {
    {"max_records", &MaxRecord},
    {"remain_records", &RemainLines},
    {"show_ascii", &ShowAscii},
    {"show_desc", &ShowDesc},
    {"show_parsing", &ShowParsing},
    {NULL, NULL}
};

void record_ipmi_msg::hexdumpD(FILE* s, void* mem, size_t len)
{
    unsigned int i, j;

    for (i = 0; i <
         len + ((len % HEXDUMP_COLS) ? (HEXDUMP_COLS - len % HEXDUMP_COLS) : 0);
         i++){
        /* print offset */
        if (i % HEXDUMP_COLS == 0){
            std::fprintf(s, "\t: ");
        }

        /* print hex data */
        if (i < len){
            std::fprintf(s, "%02x ", 0xFF & ((char*)mem)[i]);
        }
        else{/* end of block, just aligning for ASCII dump */
            std::fprintf(s, "   ");
        }

        /* print ASCII dump */
        if (i % HEXDUMP_COLS == (HEXDUMP_COLS - 1)){
            if( _showAscii ){
                for (j = i - (HEXDUMP_COLS - 1); j <= i; j++){
                    if (j >= len){ /* end of block, not really printing */
                        std::fputc(' ', s);
                    }
                    else if (std::isprint(((char*)mem)[j])){ /* printable char */
                        std::fputc(0xFF & ((char*)mem)[j], s);
                    }
                    else{ /* other char */
                        std::fputc('.', s);
                    }
                }
            }
            std::fputc('\n', s);
        }
    }
}

char *record_ipmi_msg::trim_buffer(char *buf, int len)
{
    int i, head_i = -1;
    for( i=0; i<len; i++ ){
        switch( buf[i] ){
        case ' ':
        case '\t':
            break;
        default:
            head_i = i;
            break;
        }
        if( head_i != -1 ){
            break;
        }
    }
    if( head_i == -1 ){
        return NULL;
    }
    for( i=len-1; i>head_i; i-- ){
        switch( buf[i] ){
        case ' ':
        case '\t':
        case 0x0a:
        case ';':
            buf[i] = '\0';
            break;
        default:
            goto FX_EXIT;
        }
    }
FX_EXIT:
    return &buf[head_i];
}

int record_ipmi_msg::checkDigit(char *buf, int len)
{
    int i;
    for( i=0; i<len; i++ ){
        if( !isdigit(buf[i]) ) return 0;
    }
    return 1;
}

/*
 # pound sign '#' at the beginning of the line, all line will treat as comment
 # characters after semicolon ';' will treat as comment
 # equal sign '=' is the delimiter to extract token on left side and value at right side
 # space and tab characters will be trimmed
 */
int record_ipmi_msg::parse_param_file(const char *filename)
{
    FILE *f = fopen(filename, "r");
    int lenl = 0, lenr = 0, trmLenl = 0, trmLenr = 0;
    _conf_value_t *pConf = NULL;
    if (f == NULL) {
        return 1;
    }
    char *left = (char *)malloc(BUFF_MAX_ALLOC);
    char *right = (char *)malloc(BUFF_MAX_ALLOC);
    char *dlim_ptr, *end_ptr, *headL, *headR;
    char fbuf[256];
    while (fgets(fbuf, 256, f)) {
        dlim_ptr = strstr(fbuf, "="); /* ignore line without delimiter */
        if( !dlim_ptr ) continue;

        end_ptr = strstr(dlim_ptr, ";");  /* characters after ';' will treat as comment */
        if( !end_ptr ) end_ptr = strstr(dlim_ptr, "\n");
        if( !dlim_ptr ) continue; /* editor like vi, shall add \n at last line */
        lenl = dlim_ptr - fbuf;
        fbuf[lenl] = '\0';
        lenr = end_ptr - dlim_ptr; /* include '\n' */

        if( !lenl ) continue;
        if( !lenr ) continue;

        headL = trim_buffer(&fbuf[0], lenl);
        if( !headL ) continue;
        if( headL[0] == '#' ) continue; /* lines begins with '#' will treat as comment */
        trmLenl = strlen(headL);
        if( trmLenl >= BUFF_MAX_ALLOC ) continue;
        if( !trmLenl ) continue;

        headR = trim_buffer(dlim_ptr + 1, lenr);
        if( !headR ) continue;
        trmLenr = strlen(headR);
        if( trmLenr >= BUFF_MAX_ALLOC ) continue;
        if( !trmLenr ) continue;

        memcpy(left, headL, trmLenl);
        left[trmLenl] = '\0'; /* if not assigned last character to '\0',
                                 it may remains last loop value */

        memcpy(right, headR, trmLenr);
        right[trmLenr] = '\0';

        if( !strcmp(left, "black_list") ){
            BlackList.assign(right);
            continue;
        }
        else if( !strcmp(left, "white_list") ){
            WhiteList.assign(right);
            continue;
        }

        if( !checkDigit(headR, trmLenr) ) continue;

        pConf = &conf_val[0];
        while (pConf->token){
            if (strcmp(left, pConf->token) == 0) {
                /* Param found */
                *pConf->value = atoi(right);
                break;
            }
            pConf++;
        }
    }
    fclose(f);
    free(left);
    free(right);
    if( _remainLines >= _maxRecord ){
        _remainLines = REMAIN_LINES_DEFAULT;
        _maxRecord = MAX_RECORD_DEFAULT;
    }
    return 0;
}

int record_ipmi_msg::load_ipmi_desc_file(const char *filename)
{
    char buffer[256];
    int netfn, cmd, netcmd;
    std::size_t pch, pch2, cpLen;
    std::ifstream  ipmifile (filename);
    if (ipmifile.is_open()){
        std::string iLn;
        while (std::getline(ipmifile, iLn)) {
            sscanf(iLn.c_str(), "0x%x:0x%x", &netfn, &cmd);
            pch = iLn.find("//<");
            if( pch == std::string::npos ){
                continue;
            }
            pch2 = iLn.find(">:<");
            if( pch == std::string::npos ){
                continue;
            }
            if( pch2 <= (pch + 3) ){
                continue;
            }
            if( iLn.length() <= (pch2 + 4) ){
                continue;
            }
            cpLen = iLn.copy(buffer, pch2 - (pch + 3), pch + 3);
            buffer[cpLen] = '\0';
            std::string strNetfn(buffer);

            cpLen = iLn.copy(buffer, iLn.length() - (pch2 + 4), pch2 + 3);
            buffer[cpLen] = '\0';
            std::string strCmd(buffer);
            netcmd = ((netfn & 0xff) << 8) | (cmd & 0xff);

            std::map<int, std::string>::iterator itt = _mapOfNetFn.find(netfn);
            if ( itt == _mapOfNetFn.end() ){
                _mapOfNetFn.insert(std::make_pair(netfn, strNetfn));
            }
            _mapOfNetCmd.insert(std::make_pair(netcmd, strCmd));
        }

        ipmifile.close();
    }
    return 0;
}

void load_filter_list(std::vector<std::pair<ipmi::NetFn, ipmi::Cmd>> &filterVec, std::string filterStr)
{
    char *pch = NULL;
    char *pch_cmd = NULL;
    const char delim[] = ":./";
    const char delim_cmd = ',';
    char strBuf[240];
    strncpy(strBuf, filterStr.c_str(), sizeof(strBuf)-1);

    pch = strtok(strBuf, delim);
    while (pch)  {
        if( strlen(pch) > 0 ){
            std::pair<ipmi::NetFn, ipmi::Cmd> netcmd;
            pch_cmd = strchr(pch, delim_cmd);
            if( pch_cmd ){
                *pch_cmd = '\0';
                pch_cmd++;

                if( !memcmp(pch_cmd, "0x", 2) ){
                    netcmd.second = (int)strtol(pch_cmd, NULL, 0);
                }
                else{
                    netcmd.second = atoi(pch_cmd);
                }
            }
            else{
                netcmd.second = 0xff;
            }
            if( !memcmp(pch, "0x", 2) ){
                netcmd.first = (int)strtol(pch, NULL, 0);
            }
            else{
                netcmd.first = atoi(pch);
            }
            filterVec.push_back(netcmd);
        }
        pch = strtok(NULL, delim);
    }
}

int record_ipmi_msg::checkIfDebugMode(void)
{
    std::ifstream infile(IPMI_DEBUG_FILE);

    if( infile.good() ){
        parse_param_file(IPMI_DEBUG_FILE);
        _showDesc = ShowDesc;
        _showAscii = ShowAscii;
        _showParsing = ShowParsing;
        _maxRecord = MaxRecord;
        _remainLines = RemainLines;
        load_filter_list(_black_list, BlackList);
        load_filter_list(_white_list, WhiteList);

        char logStr[180];
        int rlog = 0;
        snprintf(logStr, sizeof(logStr)-1,  "Pkt. analz. black list:%s", BlackList.c_str());
        log<level::INFO>(logStr);
        rlog = snprintf(logStr, sizeof(logStr)-1,  "Pkt. analz. white list:%s", WhiteList.c_str());
        logStr[rlog] = '\0';
        log<level::INFO>(logStr);
        if( _showDesc ){
            load_ipmi_desc_file(IPMI_NET_CMD_DESC_FILE);
        }
        _ipmiio = fopen(IPMI_PKT_FILE, "w");
        _debugMode = 1;
    }
    return 0;
}

record_ipmi_msg::record_ipmi_msg()
{
    _debugMode = 0;
    _ipmiRecordIdx = 1;
    _ipmiio = NULL;
    checkIfDebugMode();
}

record_ipmi_msg::~record_ipmi_msg()
{
    if( _ipmiio ){
        fclose(_ipmiio);
    }
}

char *record_ipmi_msg::timestamp_fn(void)
{
    static char time_buff[80];
    time_t rawtime;
    struct tm *timeinfo;

    time (&rawtime);
    timeinfo = localtime(&rawtime);

    strftime(time_buff, sizeof(time_buff), "%T", timeinfo);
    return time_buff;
}

char *record_ipmi_msg::findNetFnName(int netfn)
{
    static char ss[40];
    std::map<int, std::string>::iterator it;

    it = _mapOfNetFn.find(netfn);
    if ( it != _mapOfNetFn.end() ){
        strncpy(ss, it->second.c_str(), sizeof(ss)-1);
    }
    else{
        strncpy(ss, "Unsupport", sizeof(ss)-1);
    }
    return ss;
}

char *record_ipmi_msg::findNetCmd(int netfn, int cmd)
{
    static char ss[60];
    std::map<int, std::string>::iterator it;
    int netcmd = ((netfn & 0xff) << 8) | (cmd & 0xff);

    it = _mapOfNetCmd.find(netcmd);
    if ( it != _mapOfNetCmd.end() ){
        strncpy(ss, it->second.c_str(), sizeof(ss)-1);
    }
    else{
        strncpy(ss, "Unspecified", sizeof(ss)-1);
    }
    return ss;
}

char *record_ipmi_msg::getCompCode(int cc)
{
    static char ss[40];

    switch( cc ){
    case IPMI_CC_OK:
        strncpy(ss, "OK", sizeof(ss)-1);
        break;
    case IPMI_CC_SYSTEM_INFO_PARAMETER_NOT_SUPPORTED:
        strncpy(ss, "Parameter Not Support", sizeof(ss)-1);
        break;
    case IPMI_CC_SYSTEM_INFO_PARAMETER_SET_READ_ONLY:
        strncpy(ss, "Parameter Read Only", sizeof(ss)-1);
        break;
    case IPMI_CC_BUSY:
        strncpy(ss, "Busy", sizeof(ss)-1);
        break;
    case IPMI_CC_INVALID:
        strncpy(ss, "Invalid", sizeof(ss)-1);
        break;
    case IPMI_CC_TIMEOUT:
        strncpy(ss, "Timeout", sizeof(ss)-1);
        break;
    case IPMI_CC_OUT_OF_SPACE:
        strncpy(ss, "Out of space", sizeof(ss)-1);
        break;
    case IPMI_CC_INVALID_RESERVATION_ID:
        strncpy(ss, "Invalid reservation ID", sizeof(ss)-1);
        break;
    case IPMI_CC_REQ_DATA_TRUNCATED:
        strncpy(ss, "Data truncated", sizeof(ss)-1);
        break;
    case IPMI_CC_REQ_DATA_LEN_INVALID:
        strncpy(ss, "Length invalid", sizeof(ss)-1);
        break;
    case IPMI_CC_PARM_OUT_OF_RANGE:
        strncpy(ss, "Parameter out of range", sizeof(ss)-1);
        break;
    case IPMI_CC_REQUESTED_TOO_MANY_BYTES:
        strncpy(ss, "Too many bytes", sizeof(ss)-1);
        break;
    case IPMI_CC_SENSOR_INVALID:
        strncpy(ss, "Sensor invalid", sizeof(ss)-1);
        break;
    case IPMI_CC_INVALID_FIELD_REQUEST:
        strncpy(ss, "Invalid field request", sizeof(ss)-1);
        break;
    case IPMI_CC_ILLEGAL_COMMAND:
        strncpy(ss, "Illegal command", sizeof(ss)-1);
        break;
    case IPMI_CC_RESPONSE_ERROR:
        strncpy(ss, "Response error", sizeof(ss)-1);
        break;
    case IPMI_CC_INSUFFICIENT_PRIVILEGE:
        strncpy(ss, "Insufficient privilege", sizeof(ss)-1);
        break;
    default:
        strncpy(ss, "Unspecific", sizeof(ss)-1);
        break;
    }
    return ss;
}

int filterCheck(std::vector<std::pair<ipmi::NetFn, ipmi::Cmd>> &filterList, int black_white, ipmi::NetFn netFn, ipmi::Cmd cmd)
{
    if( black_white ){
        /* black list */
        for (auto it = filterList.begin(); it != filterList.end(); ++it) {
            if( (it->second == 0xff) && (it->first == netFn) ){
                return 0;
            }
            if( (it->second == cmd) && (it->first == netFn) ){
                return 0;
            }
        }

        /* pass through */
        return 1;
    }
    else{
        if( filterList.empty() ){
            return 1;
        }

        /* white list */
        for (auto it = filterList.begin(); it != filterList.end(); ++it) {
            if( (it->second == 0xff) && (it->first == netFn) ){
                return 1;
            }
            if( (it->second == cmd) && (it->first == netFn) ){
                return 1;
            }
        }

        /* block out */
        return 0;
    }
}

int record_ipmi_msg::show_ipmi_req_msg(ipmi::message::Request::ptr request,
    std::string& sender, uint8_t channel, ipmi::NetFn netFn,
    ipmi::Cmd cmd, uint8_t userId, ipmi::Privilege privilege
)
{
    if( _debugMode ){
        if( !filterCheck(_black_list, 1, netFn, cmd) ){
            return 2;
        }
        if( !filterCheck(_white_list, 0, netFn, cmd) ){
            return 3;
        }
        if( _ipmiRecordIdx > _maxRecord ){
            char cmdBuf[72];
            char buffer[80];
            _ipmiRecordIdx = _remainLines;
            std::fflush(_ipmiio);
            std::fclose(_ipmiio);
            sprintf(cmdBuf, "sed -i -e '1,/%s/d' %s", DELETE_PATTERN, IPMI_PKT_FILE);
            system(cmdBuf);
            if( (2 * _remainLines) > _maxRecord ){ /* add delete pattern at end of  */
                FILE * fp = NULL;
                int tagLine = 0;
                sprintf(cmdBuf, "cat -n %s | grep %s | head -n %d | tail -n 1",
                               IPMI_PKT_FILE, END_PATTERN, _maxRecord - _remainLines);
                fp = popen(cmdBuf, "r");
                if( fp ){
                    fgets(buffer, sizeof (buffer),fp);
                    tagLine = atoi(buffer);
                    pclose(fp);
                }
                if( tagLine ){
                    sprintf(cmdBuf, "sed -i -e '%d a %s' %s", tagLine, DELETE_PATTERN, IPMI_PKT_FILE);
                    system(cmdBuf);
                }
                else{
                    _ipmiRecordIdx = 1;
                }
            }
            else{
                _ipmiRecordIdx = _remainLines;
            }
            _ipmiio = fopen(IPMI_PKT_FILE, "a");
        }
        if( _showDesc ){
            std::fprintf(_ipmiio,
                "In: Sender:%s, Chan 0x%02x,NetFn 0x%02x,CMD: 0x%02x,user: 0x%02x,priv: 0x%02x\n"
                "   (%s)  %s/%s \n",
                sender.c_str(), channel, netFn, cmd, userId, static_cast<uint8_t>(privilege),
                timestamp_fn(), findNetFnName(netFn), findNetCmd(netFn, cmd) );
        }
        else{
            struct sysinfo s_info;
            sysinfo(&s_info);
            std::fprintf(_ipmiio,
                "In:%ld-0x%02x,0x%02x,0x%02x\n",
               s_info.uptime,channel, netFn, cmd);
        }
        hexdumpD(_ipmiio, (void*)request->payload.raw.data(), request->payload.raw.size());
        return 0;
    }
    return 1;
}

void record_ipmi_msg::show_ipmi_resp_msg(ipmi::message::Response::ptr response)
{
    if( _debugMode ){
        if( _showDesc ){
            std::fprintf(_ipmiio, "\nOut:(0x%x) %s\n", response->cc, getCompCode(response->cc));
        }
        else{
            std::fprintf(_ipmiio, "\nOut:(0x%x)\n", response->cc);
        }
        hexdumpD(_ipmiio, (void*)response->payload.raw.data(), response->payload.raw.size());
        std::fprintf(_ipmiio, "%s\n", END_PATTERN);
        if( _ipmiRecordIdx == (_maxRecord - _remainLines) ){
            std::fprintf(_ipmiio, DELETE_PATTERN "\n");
        }
        std::fflush(_ipmiio);
        _ipmiRecordIdx++;
    }
}
