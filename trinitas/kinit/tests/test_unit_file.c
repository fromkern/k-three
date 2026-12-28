/* SPDX-License-Identifier: EUPL-1.2 */
#include <assert.h>
#include <string.h>
#include "../linux/manager.h"

static struct ki_service service;
static char description[KM_DESCRIPTION], reload[KC_TEXT];
static struct ki_config_error error;

static int parse(const char *path, const char *text)
{
    char buf[4096];
    size_t n = strlen(text);
    assert(n < sizeof(buf));
    memcpy(buf, text, n + 1);
    return km_parse(path, buf, n, &service, description, reload, &error);
}

int main(void)
{
    const char *good = "# comment\r\n[Unit]\r\nDescription=Memory report\n"
        "After=console.service local-fs.target\nRequires=console.service\n"
        "[Service]\nExecStart=/bin/kbox echo 'a b'\nExecReload=/bin/kbox pid\nRestart=on-failure\n"
        "[Install]\nWantedBy=multi-user.target\n";
    char nul[] = "[Unit]\n\0[Service]\n";
    assert(!parse("/run/check.service", good));
    assert(!strcmp(service.name, "check") && !strcmp(description, "Memory report"));
    assert(!strcmp(reload, "/bin/kbox pid"));
    assert(service.argc == 3 && !strcmp(service.args[2], "a b"));
    assert(service.after_count == 2 && !strcmp(service.after[0], "console"));
    assert(!strcmp(service.after[1], "local-fs.target"));
    assert(service.requires_count == 1 && !strcmp(service.requires[0], "console"));
    assert(service.restart == KI_CONFIG_RESTART_FAILURE);
    assert(parse("check.target", good));
    assert(!parse("check.service", "[Unit]\n[Service]\nExecStart=/a\nType=notify\n"
                  "[Install]\nWantedBy=multi-user.target"));
    assert(service.type == KM_NOTIFY);
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\nType=notify\n"
                 "Type=oneshot\n[Install]\nWantedBy=multi-user.target"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\n"
                 "ExecReload=relative\n[Install]\nWantedBy=multi-user.target"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/bin/ksh\n"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\n"
                "ExecStart=/b\n[Install]\nWantedBy=multi-user.target"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\n"
                "User=other\n[Install]\nWantedBy=multi-user.target"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\n"
                "[Install]\nWantedBy=other.target"));
    assert(km_parse("x.service", nul, sizeof(nul) - 1, &service, description, reload, &error));
    assert(!parse("/etc/kinit/services/native.service",
                  "# comment\n[Service]\nName=native\nExec=/bin/ksh"));
    assert(!description[0] && !strcmp(service.name, "native"));
    return 0;
}
