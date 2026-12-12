#pragma once
namespace wifi {
/** Start Wi-Fi station mode. Sets app::WIFI_CONNECTED_BIT when an IP is obtained
 *  and keeps reconnecting forever if the AP drops. Non-blocking. */
void start();
}
