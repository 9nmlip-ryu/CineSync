// Non-Windows stand-ins for the PotPlayer and WASAPI glue so the room logic can
// be built and tested on macOS/Linux. Rooms use the simulated player here.
#include "room.h"

QString playerTitle(quintptr){return {};}
QList<PotTarget> openPlayers(){return {};}
bool closeReplacedPlayer(const PotTarget &,const PotTarget &){return false;}
Transport exchangePlayer(const PotTarget &,Command,const Epoch &,quint64){return {};}
bool startLoopback(Room *){return false;}
void stopLoopback(Room *){}
