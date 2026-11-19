/* Shared regression cases against the production BG hook. Included after stock(). */
static void testBgReject(const char *why) {
    portControlLevelBegin(LEVELID_CONTROL,fixture);
    portControlBgReady();
    check(!s_cpLive && g_BgPortals==stockportals &&
          ptr_bgdata_room_fileposition_list==stockrooms,why);
}
static void testBgCases(void) {
    s32 i,n;
    const s32 counts[]={1,141,147,148,PORTMAX-3};
    for(i=0;i<sizeof(counts)/sizeof(counts[0]);i++) {
        stock();n=counts[i];
        for(s32 j=0;j<PORTMAX;j++)
            stockportals[j].offset_portal=j<n?(bg_portal_entry *)&oldportal:NULL;
        portControlLevelBegin(LEVELID_CONTROL,fixture);portControlBgReady();
        check(s_cpLive && g_MaxNumRooms==95,"dynamic portal count goes live");
        check(!memcmp(g_BgPortals,stockportals,n*sizeof(stockportals[0])),"all original portals preserved");
        check(g_BgPortals[n].connectedRoom1==91 && g_BgPortals[n].connectedRoom2==93,"dynamic 91->93 portal");
        check(g_BgPortals[n+1].connectedRoom1==93 && g_BgPortals[n+1].connectedRoom2==94,"dynamic 93->94 portal");
        check(!g_BgPortals[n+2].offset_portal,"dynamic terminator");
    }
    stock();stockrooms[93].pPriMappingBin=(void *)1;
    testBgReject("occupied room 93 fails closed");
    stock();stockrooms[94].pPriMappingBin=(void *)1;
    testBgReject("occupied room 94 fails closed");
    stock();g_MaxNumRooms=91;testBgReject("unexpected room count fails closed");
    stock();stockportals[0].offset_portal=NULL;testBgReject("empty portal table fails closed");
    for(n=PORTMAX-2;n<=PORTMAX;n++) {
        stock();
        for(i=0;i<n;i++) stockportals[i].offset_portal=(bg_portal_entry *)&oldportal;
        testBgReject("full or unterminated portal table fails closed");
    }
    stock();portControlLevelBegin(LEVELID_CONTROL,fixture);s_cpPrepared=0;
    portControlBgReady();check(!s_cpLive,"unprepared stan fails closed");
    stock();portControlLevelBegin(LEVELID_CONTROL,fixture);g_BgPortals=NULL;
    portControlBgReady();check(!s_cpLive,"missing portal table fails closed");
    stock();portControlLevelBegin(LEVELID_CONTROL,fixture);ptr_bgdata_room_fileposition_list=NULL;
    portControlBgReady();check(!s_cpLive,"missing room table fails closed");
    stock();stockrooms[93].pPriMappingBin=(void *)1;
    testBgReject("final rejected Control remains inactive");
}
