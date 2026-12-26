/* DOS preparation overview. The detailed page still owns ready counts,
   targeting, class abilities and rest controls. Share the row walk for
   input and drawing so gaps in a partially learned book cannot drift. */
static void classic_plan(App *a, const uint32_t *palette, int mx, int my) {
    unsigned book=member_book(a);
    CampaignMember *pc=&a->campaign.party[a->spell_member];
    uint32_t *page=a->classic_frame;
    char text[64];
    /* The illustration fades, while the lettering keeps its UI colors. */
    const uint32_t *ink=a->game.palettes[a->game.palette_count>4 ? 4 : a->palette];
    if (palette) {
        for (int j=0;j<2;++j) {
            Wall *bg=&a->magic_art[book][j];
            for (int i=0;i<320*200;++i) page[j*64000+i]=palette[bg->pixels ? bg->pixels[i] : 0];
        }
        Wall *tabs=&a->magic_tabs[book];
        load_interface_art(&a->game,tabs,0,a->game.interface_base+0x4a+(book==SPELL_MAGE),48,28);
        for (int j=0;j<2;++j) {
            int x=j ? 269 : 6+66*(int)a->spell_member;
            if (tabs->pixels) for (int i=0;i<48*14;++i) {
                unsigned k=tabs->pixels[14*48+i];
                if (k!=254) page[320*(i/48)+x+i%48]=palette[k];
            }
            dos_text(a,1,page,320,x+24,2,2,j ? "DONE" : pc->name,ink);
        }
    } else if (my<16 && mx>=268) {
        a->planning=false;
        return;
    }
    for (unsigned tier=0;tier<6;++tier) {
        int left=10+102*(int)(tier%3),top=tier<3 ? 18 : 228;
        unsigned capacity=campaign_spell_slots(&a->game,pc,book,tier);
        if (palette) {
            snprintf(text,sizeof text,"LEVEL %u",tier+1);
            dos_text(a,1,page,320,left+47,top,2,text,ink);
            snprintf(text,sizeof text,"(%u MAX)",capacity);
            dos_text(a,1,page,320,left+47,top+12,2,text,ink);
        }
        int y=top+42;
        unsigned entries=a->game.original.book_entries[book][tier];
        for (unsigned j=0;j<entries && j<SPELLS_PER_TIER;++j) {
            unsigned k=tier*SPELLS_PER_TIER+j,count=pc->spellbook[book][k]&15;
            unsigned spell=book*SPELLS_PER_BOOK+k;
            if (count==15 || campaign_class_power(spell)) continue;
            if (palette) {
                char name[45];
                spell_name(a,spell,name,sizeof name);
                snprintf(text,sizeof text,"[-][+]%u ",count);
                int start=left+(int)dos_text(a,1,page,320,left,y,0,text,ink);
                int end=start;
                for (unsigned i=0;name[i];++i) {
                    unsigned c=(unsigned char)name[i];
                    if (c<128) end+=a->dos.spacing[1][c];
                    if (end>left+98) { name[i]=0; break; }
                }
                dos_text(a,1,page,320,start,y,0,name,ink);
            } else if (my>=y && my<y+12 && mx>=left && mx<left+22) {
                if (!campaign_plan_spell(&a->game,pc,spell,mx<left+11 ? -1 : 1))
                    say(a,"CANNOT CHANGE PLAN");
                return;
            }
            y+=12;
        }
    }
    if (palette) {
        if (a->message_time>0) dos_text(a,1,page,320,160,197,2,a->message,ink);
        scale_vga(a,page,0,320,400);
    }
}
