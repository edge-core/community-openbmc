#include <stdio.h>
#include <map>
#include <ipmid/handler.hpp>
#include <ipmid/message.hpp>
#include <ipmid/api-types.hpp>

class record_ipmi_msg 
{
  public:

    record_ipmi_msg();
    ~record_ipmi_msg();
    int show_ipmi_req_msg(ipmi::message::Request::ptr request, std::string& sender,
        uint8_t channel, ipmi::NetFn netFn, ipmi::Cmd cmd, uint8_t userId, ipmi::Privilege privilege);
    void show_ipmi_resp_msg(ipmi::message::Response::ptr response);

  private:
    FILE *_ipmiio;
    int _debugMode;
    int _ipmiRecordIdx;
    int _showAscii;
    int _showDesc;
    int _showParsing;
    int _maxRecord;
    int _remainLines;
    std::vector<std::pair<ipmi::NetFn, ipmi::Cmd>> _black_list;
    std::vector<std::pair<ipmi::NetFn, ipmi::Cmd>> _white_list;
    int checkIfDebugMode(void);
    int parse_param_file(const char *fileName);
    int load_ipmi_desc_file(const char *filename);
    char *trim_buffer(char *buf, int len);
    int checkDigit(char *buf, int len);
    void hexdumpD(FILE* s, void* mem, size_t len);
    char *timestamp_fn(void);
    char *findNetFnName(int netfn);
    char *findNetCmd(int netfn, int cmd);
    char *getCompCode(int cc);
    std::map<int, std::string> _mapOfNetCmd;
    std::map<int, std::string> _mapOfNetFn;
};
