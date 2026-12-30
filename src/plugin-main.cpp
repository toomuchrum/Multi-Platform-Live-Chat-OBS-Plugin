#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QPointer>
#include "chat-aggregator.hpp"
#include "websocket-server.hpp"
#include "chat-dock.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("multi-platform-chat","en-US")

static ChatAggregator *aggregator=nullptr;
static WebSocketServer *server=nullptr;
static QPointer<ChatDock> dock;
static constexpr const char *dockId="multi-platform-chat-dock";

MODULE_EXPORT const char *obs_module_name(void){return "Multi-Platform Chat";}
MODULE_EXPORT const char *obs_module_description(void){return "Native OBS chat dock with opt-in local collector";}
MODULE_EXPORT const char *obs_module_author(void){return "The Culture War / Multi-Platform Chat contributors";}

static void shutdown(){
    if(dock){
        obs_frontend_remove_dock(dockId);
        if(dock)delete dock.data();
        dock.clear();
    }
    delete server;server=nullptr;
    delete aggregator;aggregator=nullptr;
}
bool obs_module_load(void){
    try{
        aggregator=new ChatAggregator();
        server=new WebSocketServer(8765);
        server->setChatAggregator(aggregator);
        dock=new ChatDock();
        dock->setChatAggregator(aggregator);
        dock->setLocalBridge(server);
        if(!obs_frontend_add_dock_by_id(dockId,"Multi-Platform Chat",dock.data())){
            blog(LOG_ERROR,"[multi-platform-chat] Could not register OBS dock");
            shutdown();return false;
        }
        if(!server->isRunning())blog(LOG_WARNING,"[multi-platform-chat] Local collector port unavailable; native chat still available");
        blog(LOG_INFO,"[multi-platform-chat] Native dock registered");
        return true;
    }catch(...){
        blog(LOG_ERROR,"[multi-platform-chat] Initialization failed");shutdown();return false;
    }
}
void obs_module_unload(void){shutdown();}
