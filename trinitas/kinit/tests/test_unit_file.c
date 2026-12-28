/* SPDX-License-Identifier: EUPL-1.2 */
#include <assert.h>
#include <string.h>
#include "../linux/manager.h"

static struct ki_service service;
static char description[KM_DESCRIPTION], reload[KC_TEXT];
static long watchdog;
static struct ki_config_error error;

static int parse(const char *path, const char *text)
{
    char buf[4096];
    size_t n = strlen(text);
    assert(n < sizeof(buf));
    memcpy(buf, text, n + 1);
    return km_parse(path, buf, n, &service, description, reload, &watchdog, &error);
}

static struct km_trigger trigger;
static int parse_trigger(const char *path, const char *text)
{
    char buf[512];
    size_t n = strlen(text);
    assert(n < sizeof(buf));
    memcpy(buf, text, n + 1);
    return km_parse_trigger(path, buf, n, &service, &trigger, &error);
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
    assert(service.type == KM_NOTIFY && !watchdog);
    assert(!parse("check.service", "[Unit]\n[Service]\nExecStart=/a\nType=notify\n"
                  "WatchdogSec=5\n[Install]\nWantedBy=multi-user.target"));
    assert(watchdog == 5000);
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\nWatchdogSec=5\n"
                 "[Install]\nWantedBy=multi-user.target"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\nType=notify\n"
                 "WatchdogSec=3812798743\n[Install]\nWantedBy=multi-user.target"));
    assert(parse("check.service", "[Unit]\n[Service]\nExecStart=/a\nType=notify\n"
                 "WatchdogSec=5\nWatchdogSec=9\n[Install]\nWantedBy=multi-user.target"));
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
    assert(km_parse("x.service", nul, sizeof(nul) - 1, &service, description, reload, &watchdog, &error));
    assert(!parse("/etc/kinit/services/native.service",
                  "# comment\n[Service]\nName=native\nExec=/bin/ksh"));
    assert(!description[0] && !strcmp(service.name, "native"));
    assert(parse_trigger("/tmp/demo.timer", "[Timer]\nOnActiveSec=12ms") == 1);
    assert(service.type == KM_TIMER && !strcmp(service.name, "demo.timer"));
    assert(trigger.delay == 12 && !strcmp(trigger.service, "demo"));
    assert(parse_trigger("demo.timer", "[Timer]\nOnActiveSec=3s\nUnit=b.service\n") == 1);
    assert(trigger.delay == 3000 && !strcmp(trigger.service, "b"));
    assert(parse_trigger("demo.timer", "[Timer]\nOnActiveSec=3812798743") < 0);
    assert(parse_trigger("demo.timer", "[Timer]\nOnActiveSec=0") < 0);
    assert(parse_trigger("demo.timer", "[Timer]\nOnActiveSec=1\nOnActiveSec=2") < 0);
    assert(parse_trigger("demo.path", "[Path]\nPathExists=/tmp/marker") == 1);
    assert(service.type == KM_PATH_UNIT && !strcmp(trigger.path, "/tmp/marker"));
    assert(parse_trigger("demo.path", "[Path]\nPathExists=relative") < 0);
    assert(parse_trigger("demo.path", "[Timer]\nOnActiveSec=1") < 0);
    assert(parse_trigger("demo.path", "[Path]\nPathExists=/a\nUnit=foo.target") < 0);
    return 0;
}
