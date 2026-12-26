/* C+f4b0. Only descend from an owned slot. Unopened containers in
   the world also have stock records and are not party possessions. */
static bool notice_item_tree(const App *a, int type, bool *visited) {
    if (type==114) return true;
    if (type<0) return false;
    int index=campaign_container_index(&a->game,type);
    if (index<0 || index>=CAMP_CONTAINERS+ORIGINAL_CONTAINERS || visited[index]) return false;
    visited[index]=true;
    for (unsigned i=0;i<campaign_container_slots(&a->game,index);++i)
        if (notice_item_tree(a,campaign_container_item(&a->campaign,&a->game,index,i),visited)) return true;
    return false;
}

static bool notice_church_key(const App *a) {
    bool visited[CAMP_CONTAINERS+ORIGINAL_CONTAINERS]={false};
    const Campaign *c=&a->campaign;
    if (c->cursor_item && notice_item_tree(a,(int)c->cursor_item-1,visited)) return true;
    for (unsigned i=0;i<campaign_size(c);++i) {
        const CampaignMember *pc=c->party+i;
        if (pc->conditions&0x8000) continue;
        for (unsigned j=0;j<CAMPAIGN_SLOTS;++j)
            if (notice_item_tree(a,pc->inventory[j],visited)) return true;
    }
    return false;
}
