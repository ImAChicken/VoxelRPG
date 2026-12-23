#pragma once
#include <string>

namespace net {
// This machine's address on its network, as others there would type it ("192.168.1.20"; "" none). Nothing is sent: the
// system is only asked which address it would send from (app-side of server/LanHost.h)
std::string lanAddress();
}
