#if defined _veltor_factions_included
    #endinput
#endif
#define _veltor_factions_included

// VELTOR civilian organizations and government factions are separate systems.
// Headquarters/parking coordinates are development placeholders.
#define FACTION_LSPD 1
#define FACTION_EMS 2
#define FACTION_COUNT 2
#define FACTION_MAX_RANK 5
#define FACTION_MAX_CARS 3
#define FACTION_CAR_COOLDOWN 45
#define FACTION_CHAT_COOLDOWN 2
#define FACTION_MAP_ICON 9

new Float:gFactionHQX[3] = {0.0, 1554.6, 1177.7};
new Float:gFactionHQY[3] = {0.0, -1675.6, -1323.8};
new Float:gFactionHQZ[3] = {0.0, 16.2, 14.1};
new Float:gFactionGarageX[3] = {0.0, 1588.4, 1186.2};
new Float:gFactionGarageY[3] = {0.0, -1668.2, -1342.0};
new Float:gFactionGarageZ[3] = {0.0, 5.9, 13.9};
new Float:gFactionGarageA[3] = {0.0, 90.0, 270.0};

stock FactionModel(factionid)
{
    switch (factionid)
    {
        case FACTION_LSPD: return 596; // LSPD patrol car
        case FACTION_EMS: return 416; // Ambulance
    }
    return 0;
}

stock FactionName(factionid, name[], length)
{
    switch (factionid)
    {
        case FACTION_LSPD: format(name, length, "LSPD");
        case FACTION_EMS: format(name, length, "EMS");
        default: format(name, length, "Unknown");
    }
    return 1;
}

stock bool:FactionSQL(const query[])
{
    new DBResult:r=db_query(gDb,query);
    if (!r) return false;
    db_free_result(r);
    return true;
}

stock bool:FactionInitDB()
{
    if (!FactionSQL("CREATE TABLE IF NOT EXISTS factions (id INTEGER PRIMARY KEY CHECK(id IN (1,2)), name TEXT NOT NULL UNIQUE)"))
        return false;
    if (!FactionSQL("CREATE TABLE IF NOT EXISTS faction_members (player TEXT PRIMARY KEY COLLATE NOCASE, faction_id INTEGER NOT NULL CHECK(faction_id IN (1,2)), rank INTEGER NOT NULL CHECK(rank BETWEEN 1 AND 5), joined_at INTEGER NOT NULL)"))
        return false;
    if (!FactionSQL("CREATE TABLE IF NOT EXISTS faction_events (id INTEGER PRIMARY KEY AUTOINCREMENT, actor TEXT NOT NULL, subject TEXT NOT NULL, faction_id INTEGER NOT NULL, action TEXT NOT NULL, rank INTEGER NOT NULL, occurred_at INTEGER NOT NULL)"))
        return false;
    if (!FactionSQL("CREATE INDEX IF NOT EXISTS idx_faction_members_faction ON faction_members(faction_id,rank)"))
        return false;
    if (!FactionSQL("INSERT OR IGNORE INTO factions(id,name) VALUES(1,'LSPD')"))
        return false;
    if (!FactionSQL("INSERT OR IGNORE INTO factions(id,name) VALUES(2,'EMS')"))
        return false;
    return true;
}

stock bool:FactionLoadMember(playerid)
{
    gFaction[playerid]=0;
    gFactionRank[playerid]=0;
    gFactionDuty[playerid]=false;
    new query[180];
    format(query,sizeof query,
        "SELECT faction_id,rank FROM faction_members WHERE player='%s' LIMIT 1",
        gPlayerName[playerid]);
    new DBResult:r=db_query(gDb,query);
    if (!r) return false;
    if (db_num_rows(r)>0)
    {
        gFaction[playerid]=db_get_field_assoc_int(r,"faction_id");
        gFactionRank[playerid]=db_get_field_assoc_int(r,"rank");
    }
    db_free_result(r);
    if (gFaction[playerid]<0 || gFaction[playerid]>FACTION_COUNT)
        return false;
    if (gFaction[playerid]==0) return gFactionRank[playerid]==0;
    return gFactionRank[playerid]>=1 && gFactionRank[playerid]<=FACTION_MAX_RANK;
}

stock bool:FactionAtHQ(playerid, factionid)
{
    return factionid>=1 && factionid<=FACTION_COUNT &&
        GetPlayerInterior(playerid)==0 && GetPlayerVirtualWorld(playerid)==0 &&
        GetPlayerState(playerid)==PLAYER_STATE_ONFOOT &&
        IsPlayerInRangeOfPoint(playerid,18.0,
            gFactionHQX[factionid],gFactionHQY[factionid],gFactionHQZ[factionid]);
}

stock bool:FactionAtGarage(playerid, factionid)
{
    return factionid>=1 && factionid<=FACTION_COUNT &&
        GetPlayerInterior(playerid)==0 && GetPlayerVirtualWorld(playerid)==0 &&
        GetPlayerState(playerid)==PLAYER_STATE_ONFOOT &&
        IsPlayerInRangeOfPoint(playerid,20.0,
            gFactionGarageX[factionid],gFactionGarageY[factionid],gFactionGarageZ[factionid]);
}

stock FactionVehicleOwner(vehicleid)
{
    if (vehicleid==0 || vehicleid==INVALID_VEHICLE_ID)
        return INVALID_PLAYER_ID;
    for (new id=0;id<MAX_PLAYERS;id++)
        if (IsPlayerConnected(id) && gFactionVehicle[id]==vehicleid)
            return id;
    return INVALID_PLAYER_ID;
}

stock FactionCarCount(factionid)
{
    new count=0;
    for (new id=0;id<MAX_PLAYERS;id++)
        if (IsPlayerConnected(id) && gFaction[id]==factionid &&
            gFactionVehicle[id]!=0)
            count++;
    return count;
}

stock FactionReturnVehicle(playerid)
{
    if (gFactionVehicle[playerid]!=0)
    {
        new vehicleid=gFactionVehicle[playerid];
        gFactionVehicle[playerid]=0;
        DestroyVehicle(vehicleid);
    }
    return 1;
}

stock FactionVehicleDeath(vehicleid)
{
    new owner=FactionVehicleOwner(vehicleid);
    if (owner!=INVALID_PLAYER_ID)
    {
        gFactionVehicle[owner]=0;
        SendClientMessage(owner,C_RED,
            "Faction vehicle destroyed. Return to your garage for a new one.");
    }
    return 1;
}

stock FactionCheckVehicleEntry(playerid, PLAYER_STATE:newstate)
{
    if (newstate!=PLAYER_STATE_DRIVER && newstate!=PLAYER_STATE_PASSENGER)
        return 1;
    new vehicleid=GetPlayerVehicleID(playerid);
    new owner=FactionVehicleOwner(vehicleid);
    if (owner==INVALID_PLAYER_ID) return 1;
    if (!gAuthed[playerid] || !gFactionDuty[playerid] ||
        gFaction[playerid]!=gFaction[owner])
    {
        RemovePlayerFromVehicle(playerid);
        SendClientMessage(playerid,C_RED,
            "This vehicle is restricted to on-duty members of its faction.");
    }
    return 1;
}

stock FactionRoster(playerid)
{
    if (gFaction[playerid]==0)
    {
        SendClientMessage(playerid,C_RED,"You are not assigned to a faction.");
        return 1;
    }
    new query[175];
    format(query,sizeof query,
        "SELECT player,rank FROM faction_members WHERE faction_id=%d ORDER BY rank DESC,player LIMIT 10",
        gFaction[playerid]);
    new DBResult:r=db_query(gDb,query);
    if (!r)
    {
        SendClientMessage(playerid,C_RED,"Faction roster unavailable.");
        return 1;
    }
    SendClientMessage(playerid,C_ORANGE,"First 10 faction members:");
    for (new index=0, count=db_num_rows(r);index<count;index++)
    {
        new member[MAX_PLAYER_NAME+1],out[120];
        db_get_field_assoc(r,"player",member,sizeof member);
        format(out,sizeof out,"%s | Rank %d",member,
            db_get_field_assoc_int(r,"rank"));
        SendClientMessage(playerid,C_WHITE,out);
        db_next_row(r);
    }
    db_free_result(r);
    return 1;
}

stock FactionChat(playerid, const messageText[])
{
    if (!gFactionDuty[playerid] || gFaction[playerid]==0)
    {
        SendClientMessage(playerid,C_RED,"You must be on duty to use faction chat.");
        return 1;
    }
    if (IsMuted(playerid))
    {
        SendClientMessage(playerid,C_RED,"You are currently muted.");
        return 1;
    }
    new now=gettime();
    if (gLastChat[playerid]!=0 && now-gLastChat[playerid]<FACTION_CHAT_COOLDOWN)
    {
        SendClientMessage(playerid,C_RED,"Wait before sending another message.");
        return 1;
    }
    new message[90],out[152],name[12];
    strmid(message,messageText,4,strlen(messageText),sizeof message);
    new size=strlen(message);
    if (size==0) return 1;
    for (new i=0;i<size;i++)
        if (message[i]<32) message[i]=' ';
    FactionName(gFaction[playerid],name,sizeof name);
    format(out,sizeof out,"[%s] %s: %s",name,gPlayerName[playerid],message);
    for (new i=0;i<MAX_PLAYERS;i++)
        if (IsPlayerConnected(i) && gAuthed[i] && gFactionDuty[i] &&
            gFaction[i]==gFaction[playerid])
            SendClientMessage(i,C_ORANGE,out);
    gLastChat[playerid]=now;
    return 1;
}

stock HandleFactionCommand(playerid,const cmdtext[])
{
    if (!strcmp(cmdtext,"/factions",true))
    {
        SendClientMessage(playerid,C_ORANGE,"VELTOR RP factions: LSPD (1), EMS (2)");
        SendClientMessage(playerid,C_WHITE,
            "Joining and ranking are managed offline by the server owner.");
        SendClientMessage(playerid,C_WHITE,
            "/finfo /fbase /fduty /froster /fc /fcar /freturn");
        return 1;
    }
    if (!strcmp(cmdtext,"/finfo",true))
    {
        if (gFaction[playerid]==0)
        {
            SendClientMessage(playerid,C_WHITE,
                "You are not assigned to a faction. Use /factions.");
            return 1;
        }
        new name[12],line[150];
        FactionName(gFaction[playerid],name,sizeof name);
        format(line,sizeof line,"%s | Rank %d/5 | Duty: %s",
            name,gFactionRank[playerid],
            gFactionDuty[playerid] ? ("ON"):("OFF"));
        SendClientMessage(playerid,C_GREEN,line);
        return 1;
    }
    if (!strcmp(cmdtext,"/fbase",true))
    {
        if (gFaction[playerid]==0) return HandleFactionCommand(playerid,"/finfo");
        new factionid=gFaction[playerid];
        SetPlayerMapIcon(playerid,FACTION_MAP_ICON,
            gFactionHQX[factionid],gFactionHQY[factionid],gFactionHQZ[factionid],
            41,C_ORANGE,MAPICON_LOCAL);
        SendClientMessage(playerid,C_GREEN,"Faction headquarters marked on your map.");
        return 1;
    }
    if (!strcmp(cmdtext,"/froster",true)) return FactionRoster(playerid);
    if (!strcmp(cmdtext,"/fc ",true,4)) return FactionChat(playerid,cmdtext);
    if (!strcmp(cmdtext,"/fc",true))
    {
        SendClientMessage(playerid,C_WHITE,"Usage: /fc message");
        return 1;
    }
    if (!strcmp(cmdtext,"/fduty",true))
    {
        new factionid=gFaction[playerid];
        if (!FactionAtHQ(playerid,factionid))
        {
            SendClientMessage(playerid,C_RED,"Go to your faction HQ on foot. Use /fbase.");
            return 1;
        }
        if (gFactionDuty[playerid])
        {
            if (gFactionVehicle[playerid]!=0 &&
                CarIsOccupied(gFactionVehicle[playerid]))
            {
                SendClientMessage(playerid,C_RED,
                    "Your service vehicle is occupied. Return it before ending duty.");
                return 1;
            }
            FactionReturnVehicle(playerid);
            gFactionDuty[playerid]=false;
            SendClientMessage(playerid,C_WHITE,"Faction duty ended.");
        }
        else
        {
            gFactionDuty[playerid]=true;
            SendClientMessage(playerid,C_GREEN,"Faction duty started.");
        }
        return 1;
    }
    if (!strcmp(cmdtext,"/fcar",true))
    {
        new factionid=gFaction[playerid];
        if (!gFactionDuty[playerid] || !FactionAtGarage(playerid,factionid))
        {
            SendClientMessage(playerid,C_RED,
                "Be on duty at your faction garage to request transport.");
            return 1;
        }
        if (gFactionVehicle[playerid]!=0)
        {
            SendClientMessage(playerid,C_RED,"You already have a service vehicle.");
            return 1;
        }
        new now=gettime();
        if (gLastFactionCar[playerid]>0 &&
            now-gLastFactionCar[playerid]<FACTION_CAR_COOLDOWN)
        {
            SendClientMessage(playerid,C_RED,"Vehicle request cooldown is active.");
            return 1;
        }
        new count=FactionCarCount(factionid);
        if (count>=FACTION_MAX_CARS)
        {
            SendClientMessage(playerid,C_RED,
                "All three faction vehicles are currently in use.");
            return 1;
        }
        new Float:spawnX=gFactionGarageX[factionid]+float(count*5);
        new vehicleid=CreateVehicle(FactionModel(factionid),spawnX,
            gFactionGarageY[factionid],gFactionGarageZ[factionid],
            gFactionGarageA[factionid],-1,-1,-1);
        if (vehicleid==0 || vehicleid==INVALID_VEHICLE_ID)
        {
            SendClientMessage(playerid,C_RED,"Could not create service transport.");
            return 1;
        }
        gFactionVehicle[playerid]=vehicleid;
        gLastFactionCar[playerid]=now;
        SendClientMessage(playerid,C_GREEN,
            "Service vehicle deployed. Return it to the garage with /freturn.");
        return 1;
    }
    if (!strcmp(cmdtext,"/freturn",true))
    {
        new factionid=gFaction[playerid];
        if (gFactionVehicle[playerid]==0)
        {
            SendClientMessage(playerid,C_WHITE,"No active service vehicle.");
            return 1;
        }
        if (!FactionAtGarage(playerid,factionid) ||
            CarIsOccupied(gFactionVehicle[playerid]))
        {
            SendClientMessage(playerid,C_RED,
                "Return an empty vehicle while standing at your garage.");
            return 1;
        }
        new Float:x,Float:y,Float:z;
        GetVehiclePos(gFactionVehicle[playerid],x,y,z);
        if (!IsPlayerInRangeOfPoint(playerid,25.0,x,y,z))
        {
            SendClientMessage(playerid,C_RED,
                "Park your service vehicle near the garage first.");
            return 1;
        }
        FactionReturnVehicle(playerid);
        SendClientMessage(playerid,C_GREEN,"Service vehicle returned.");
        return 1;
    }
    return 0;
}
