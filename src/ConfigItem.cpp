#include "ConfigItem.h"
#include "Scene.h"
#include "System.h"
#include "DryRun.h"
#include "Backup.h"
#include "Framing.h"

std::vector<ConfigItem*> configRequests;

static constexpr uint32_t CONFIG_REQUEST_RETRY_MS = 500;
static constexpr int      CONFIG_REQUEST_TRIES    = 3;  // then the setting is given up on
static uint32_t           configRequestSentMs     = 0;
static bool               configRequestPending    = false;  // the front request is sent, not answered
static int                configRequestTries      = 0;      // times the front request has been sent

static bool can_send_config_request() {
    // ensure config requests are sent only when a job is not running - as it won't be processed otherwise.
    // Not during Simulate's dry run either: each request's "ok"/"error" would
    // be counted as the answer to a dry-run line.
    return (state == Idle || state == Alarm) && !dryrun_active() && !backup_active() && !framing_active();
}

// Remove the front request (answered, or given up on) and send the next
static void drop_front_config_request() {
    if (!configRequests.empty()) {
        configRequests.erase(configRequests.begin());
    }
    configRequestPending = false;
    configRequestTries   = 0;
}

static void send_next_config_request() {
    if (configRequests.empty() || !can_send_config_request()) {
        return;
    }
    if (configRequestTries >= CONFIG_REQUEST_TRIES) {
        // No answer after several tries: give up on this setting (it stays
        // unknown) rather than asking for it forever
        drop_front_config_request();
        if (configRequests.empty()) {
            return;
        }
    }
    configRequests.front()->send_request();
    configRequestSentMs  = millis();
    configRequestPending = true;
    ++configRequestTries;
}

// FluidNC answered "error:N". error:3 (Invalid $ statement) to a settings
// request means the setting does not exist in its config (an axis without
// homing, say): stop asking for it. Without this the request was sent
// again every 500 ms for as long as the pendant ran.
void config_request_error(int error) {
    if (error == 3 && configRequestPending && !configRequests.empty()) {
        drop_front_config_request();
        send_next_config_request();
    }
}

void ConfigItem::init() {
    _known = false;

    for (auto it = configRequests.begin(); it != configRequests.end(); ++it) {
        if (*it == this) {
            configRequests.erase(it);
            break;
        }
    }

    bool start_request = configRequests.empty();
    if (start_request) {
        configRequestPending = false;
        configRequestTries   = 0;
    }
    configRequests.push_back(this);
    if (start_request) {
        send_next_config_request();
    }
}

void clear_config_requests() {
    configRequests.clear();
    configRequestSentMs  = 0;
    configRequestPending = false;
    configRequestTries   = 0;
}

void service_config_requests() {
    if (!configRequests.empty() &&
        (uint32_t)(millis() - configRequestSentMs) >= CONFIG_REQUEST_RETRY_MS) {
        send_next_config_request();
    }
}

void parse_dollar(const char* line) {
    for (auto it = configRequests.begin(); it != configRequests.end(); ++it) {
        auto item = *it;

        size_t cmdlen = strlen(item->name());

        if (strncmp(line, item->name(), cmdlen) == 0 && line[cmdlen] == '=') {
            line += cmdlen + 1;
            item->got(line);

            request_redisplay();
            if (it == configRequests.begin()) {
                drop_front_config_request();
            } else {
                configRequests.erase(it);
            }
            send_next_config_request();
            break;
        }
    }
}
