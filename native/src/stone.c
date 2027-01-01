#include "unified.h"
#include "stone.h"
#include "stone_combat.h"
#include "stone_talk.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* CODE.2 +17d24..17e69. Each seal has four consecutive sizes.
   The combined seal replaces the item going into the pack (+17f47). */
static unsigned combine(unsigned packed,unsigned held) {
    if (packed<490 || packed>497 || held<490 || held>497) return 0;
    unsigned base=packed<494 ? 490 : 494;
    if (held<base || held>=base+4 || packed+held-2*base>2) return 0;
    return packed+held-base+1;
}

static bool special_hand(unsigned id) {
    return id==148 || id==199 || id==206 || id==213;
}

/* CODE.2 +17a3e, +182ce and +18335 consult object byte 53.
   Keep the second hand free of two-handed weapons. This exchange
   covers the campaign Fighters and leaves class-specific gear alone. */
static bool fighter_swap(const GameData *game,const StoneHero *h,unsigned equipped,unsigned held) {
    if (h->classes[0]!=0 || h->classes[1]!=255 || held>=game->object_definitions.count ||
        equipped>=game->object_definitions.count) return false;
    const uint8_t *items=game->object_definitions.bytes+4;
    return items[65*held+53]<2 && items[65*equipped+53]<2 &&
           stone_recovery(game,held) && stone_recovery(game,equipped);
}

static bool scroll(unsigned id) {
    return id==251 || id==277 || stone_scroll_targeted(id);
}

/* C+36485 consumes a targeted scroll before the portrait prompt.
   The prompt is modal, so a save cannot retain a half-cast spell. */
static void scroll_target(Stone *s,unsigned target) {
    if (target<3 && !s->state.party[target].maximum) return;
    if (target==3) stone_notice(s,"SPELL CANCELLED");
    else stone_scroll(s,s->scroll_caster,s->scroll_item,target);
    s->scroll_item=0;
}

static void use_hand(Stone *s,unsigned hand) {
    if (stone_ra_key(s,hand) || stone_return_scroll(s,hand) || stone_awaken(s,hand) || stone_rays(s,hand)) return;
    StoneHero *h=&s->state.party[hand/2];
    unsigned *slot=h->items+14+hand%2;
    unsigned id=*slot;
    if (scroll(id)) {
        if (!h->hp || s->state.cooldown[hand]) return;
        if (!(id==251 ? stone_mage_scroll_user(h) : stone_scroll_user(h))) {
            stone_notice(s,"CANNOT USE SCROLL");
            return;
        }
        *slot=65535;
        if (id==251) stone_invisibility(s,hand/2);
        else if (id==277) stone_create_water(s,hand/2);
        else {
            s->scroll_caster=hand/2;
            s->scroll_item=id;
        }
        return;
    }
    if (h->hp && !s->state.cooldown[hand] && stone_read(s,id)) return;
    stone_attack(s,hand);
}

static bool parchment(unsigned id) {
    return id==211 || id==513 || id==514;
}

static void control(Stone *s,SDL_Keycode key,const char *save,bool *quit) {
    if (s->create.step) {
        StoneStep step=s->create.step;
        if (key==SDLK_ESCAPE) {
            if (step==FORESEE) *quit=true;
            else stone_choose(s,7);
        } else if (key==SDLK_BACKSPACE && step==NAME) {
            char *name=s->state.party[s->create.slot].name;
            if (*name) name[strlen(name)-1]=0;
        } else if (key==SDLK_RETURN) {
            stone_choose(s,step==CLASS || step==FACE || step==FORESEE ? 6 : 0);
        } else if (key>=SDLK_1 && key<=SDLK_6 && step!=NAME && step!=KEEP && step!=ROLL)
            stone_choose(s,key-SDLK_1);
        else if (key==SDLK_R && step==ROLL) stone_choose(s,6);
        return;
    }
    if (key==SDLK_F9) {stone_notice(s,stone_resume(s,save) ? "RESTORED" : "NO VALID SAVE");return;}
    if (!s->state.party[0].hp && !s->state.party[1].hp) {
        if (key==SDLK_ESCAPE) *quit=true;
        return;
    }
    if (s->scroll_item) {
        if (key>=SDLK_1 && key<=SDLK_3) scroll_target(s,key-SDLK_1);
        else if (key==SDLK_ESCAPE) scroll_target(s,3);
        return;
    }
    if (key==SDLK_F5) {stone_notice(s,stone_save(s,save) ? "SAVED" : "SAVE FAILED");return;}
    if (s->handout) {s->handout=0;return;}
    if (key==SDLK_F3) {s->diagnostics=!s->diagnostics;return;}
    if (s->state.village.npc) {
        if (key==SDLK_ESCAPE && !s->state.village.reply) s->state.village=(StoneVillage){0};
        else if (key==SDLK_RETURN || key==SDLK_SPACE) stone_village_choose(s,0);
        else if (key>=SDLK_1 && key<=SDLK_9) stone_village_choose(s,key-SDLK_1);
        return;
    }
    if (s->state.woman) {
        if (key==SDLK_ESCAPE) *quit=true;
        else if (key==SDLK_RETURN || key==SDLK_SPACE || key==SDLK_1 || key==SDLK_2)
            stone_lost_choose(s,key==SDLK_2);
        return;
    }
    if (s->state.seer>=373 && s->state.seer<=380) {
        if (key==SDLK_ESCAPE) *quit=true;
        else if (key==SDLK_RETURN || key==SDLK_SPACE) {
            if (s->drawing) s->drawing=0;
            else if (stone_seer_next(&s->game,&s->state.seer) && s->state.seer==379 && s->interactive)
                s->drawing=SDL_GetTicks()+1;
            if (s->state.seer>=379) stone_set_flag(&s->state,30,true);
        }
        return;
    }
    if (s->state.line) { stone_dismiss(s); return; }
    if (s->automap) {
        switch (key) {
        case SDLK_UP:s->pan_x-=4;break;
        case SDLK_DOWN:s->pan_x+=4;break;
        case SDLK_LEFT:s->pan_y-=4;break;
        case SDLK_RIGHT:s->pan_y+=4;break;
        default:s->automap=false;break;
        }
        s->pan_x=(int)fmax(-s->state.x,fmin(s->map.width-1-s->state.x,s->pan_x));
        s->pan_y=(int)fmax(-s->state.y,fmin(s->map.height-1-s->state.y,s->pan_y));
        return;
    }
    if ((s->state.held==52 || s->state.held==46 || s->state.held==49) && (key==SDLK_H || key==SDLK_J)) {
        if (!stone_potion(s,key==SDLK_J)) stone_ointment(s,key==SDLK_J);
        return;
    }
    if (key==SDLK_R && (stone_ra_key(s,4) || stone_chain(s) || stone_lute(s) || stone_read(s,s->state.held))) return;
    if (s->inventory>=0) {
        if (s->sack_open) {s->sack_open=false;return;}
        if (key==SDLK_TAB && s->inventory>=0) s->inventory=(s->inventory+1)%(s->state.party[2].maximum ? 3 : 2);
        else {s->automap=false;s->inventory=-1;}
        return;
    }
    switch (key) {
    case SDLK_ESCAPE:*quit=true;break;
    case SDLK_1:case SDLK_2:case SDLK_3:case SDLK_4:use_hand(s,key-SDLK_1);break;
    case SDLK_G:
        s->smooth=!s->smooth;
        if (!s->smooth) stone_turn(s,round(s->state.heading/45)*45-s->state.heading);
        stone_notice(s,s->smooth ? "SMOOTH MOVEMENT" : "STEP MOVEMENT");
        break;
    case SDLK_M:s->pan_x=s->pan_y=0;s->automap=true;break;
    case SDLK_I:s->inventory=0;break;
    case SDLK_W:case SDLK_UP:stone_move(s,1,0);break;
    case SDLK_S:case SDLK_DOWN:stone_move(s,-1,0);break;
    case SDLK_Q:stone_move(s,0,-1);break;
    case SDLK_E:stone_move(s,0,1);break;
    case SDLK_A:case SDLK_LEFT:stone_turn(s,-45);break;
    case SDLK_D:case SDLK_RIGHT:stone_turn(s,45);break;
    case SDLK_SPACE:if (!stone_wall_use(s,-1,-1) && !stone_contact(s)) stone_use(s,128,128,true);break;
    }
}

static void click(Stone *s,int x,int y,bool right,const char *save,bool *quit) {
    if (s->create.step) {
        StoneStep step=s->create.step;
        if (y>=276 && y<398 && x>=268 && x<316 && step<=ROLL) {
            if (step==FORESEE && !(s->create.ready[0] && s->create.ready[1])) *quit=true;
            else stone_choose(s,step==FORESEE ? 6 : 7);
        } else if (y>=276 && y<398 && x>=215 && x<263 && (step==CLASS || step==FACE)) stone_choose(s,6);
        else if (step==FORESEE || step==SEX || step==KEEP) {
            if (y>=91 && y<213 && x>=109 && x<210 && (x-109)%53<48) stone_choose(s,(x-109)/53);
        } else if (step==ROLL) {
            if (y>=91 && y<213 && x>=83 && x<237) stone_choose(s,x<131 ? 6 : 0);
        } else if (step!=NAME && x>=3 && x<316 && (x-3)%53<48) {
            static const int top[]={13,67,91,91,67,13};
            int n=(x-3)/53;
            if (y>=top[n] && y<top[n]+122) stone_choose(s,n);
        }
        return;
    }
    if (!s->state.party[0].hp && !s->state.party[1].hp) {
        if (x>=109 && x<=131 && y>=354 && y<=383) control(s,SDLK_F9,save,quit);
        return;
    }
    if (s->handout) {s->handout=0;return;}
    s->cursor_x=x;
    s->cursor_y=y;
    if (s->scroll_item) {
        if (right) scroll_target(s,3);
        else if (x>=4 && x<52 && y>=312 && y<392) scroll_target(s,2);
        else if (y>=301 && y<381 && ((x>=57 && x<105) || (x>=215 && x<263)))
            scroll_target(s,x>=215);
        return;
    }
    if (s->automap) {
        SDL_Keycode key=y<30 ? SDLK_UP : y>370 ? SDLK_DOWN :
            x<20 ? SDLK_LEFT : x>224 && x<244 ? SDLK_RIGHT : SDLK_RETURN;
        control(s,key,save,quit);
        return;
    }
    if (s->state.village.npc) {
        if (right && !s->state.village.reply) s->state.village=(StoneVillage){0};
        else if (s->state.village.reply) stone_village_choose(s,0);
        else if (y>=222) for (unsigned i=0;i<SP_CHOICES;i++) {
            if ((unsigned)y<s->choice_bottom[i]) {stone_village_choose(s,i);break;}
        }
        return;
    }
    if (s->state.woman) {
        if (right && s->state.woman==LOST_OFFER) {
            s->state.woman=0;
            s->state.flags[123/8]|=1u<<(123%8);
            return;
        }
        if (s->choice_y && y<220) return;
        stone_lost_choose(s,s->choice_y && (unsigned)y>=s->choice_y);
        return;
    }
    if (s->state.line || (s->state.seer>=373 && s->state.seer<=380)) {control(s,SDLK_RETURN,save,quit);return;}
    if (s->inventory>=0) {
        if (s->sack_open) {
            if (x>=242 && x<318 && y>=189 && y<257) {
                unsigned i=(x-242)/19+4*((y-189)/34),bit=1u<<i;
                if (s->state.sack_taken&bit) {
                    if (s->state.held==s->supplies[i]) {
                        s->state.sack_taken&=~bit;
                        s->state.held=65535;
                    }
                } else if (s->state.held==65535) {
                    s->state.sack_taken|=bit;
                    s->state.held=s->supplies[i];
                }
                return;
            }
            s->sack_open=false;
        }
        if (x>=80 && x<240 && y>=100 && y<150) {
            unsigned *slot=&s->state.party[x/80-1].items[17];
            unsigned held=s->state.held;
            if (held==142 || held==144 || ((*slot==142 || *slot==144) && held<s->game.object_definitions.count
                && s->game.object_definitions.bytes[4+65*held+47]==3)) {
                s->state.held=*slot;
                *slot=held;
            }
            return;
        }
        /* DOS uses the paper doll to swap either hand with the cursor. */
        if (x>=80 && x<240 && y>=150 && y<225) {
            unsigned *slot=&s->state.party[x/80-1].items[14+(x%80>=40)];
            unsigned held=s->state.held;
            if (fighter_swap(&s->game,&s->state.party[x/80-1],*slot,held) ||
                parchment(held) || scroll(held) || special_hand(held) || ((scroll(*slot) || special_hand(*slot)) && held==65535) ||
                ((parchment(*slot) || scroll(*slot) || special_hand(*slot) || *slot==65535) && held<s->game.object_definitions.count
                && (stone_recovery(&s->game,held) || s->game.object_definitions.bytes[4+65*held+47]==2))) {
                s->state.held=*slot;
                *slot=held;
            }
            return;
        }
        if ((x>=80 || s->state.party[2].maximum) && x<240 && y>=296 && y<398) {
            s->inventory=x<80 ? 2 : x>=160;
            s->selected=(x%80)/20+4*((y-296)/34);
            unsigned *slot=&s->state.party[s->inventory].items[s->selected];
            if (!right && s->state.held==65535 && *slot==366) {
                s->sack_open=stone_supplies(s);
                return;
            }
            if (!right && s->state.held==65535 && stone_read(s,*slot)) return;
            if (right || s->state.held!=65535) {
                unsigned seal=combine(*slot,s->state.held);
                if (seal) {
                    *slot=seal;
                    s->state.held=65535;
                    stone_notice(s,"THE PIECES FIT TOGETHER");
                    return;
                }
                unsigned previous=*slot;
                *slot=s->state.held;
                s->state.held=previous;
            }
        }
        else s->inventory=-1;
        return;
    }
    if (!right && y>=265 && y<297) {
        for (int j=0;j<4;j++) {
            int left=(j>=2 ? 215 : 57)+32*(j%2);
            if (x>=left && x<left+16) {use_hand(s,j);return;}
        }
    }
    if (x>=32 && x<288 && y>=4 && y<260) {
        stone_use(s,x-32,y-4,right);
        return;
    }
    if (x>=136 && x<184 && y>=286 && y<361) {
        static const SDL_Keycode pad[]={SDLK_A,SDLK_W,SDLK_D,SDLK_A,SDLK_W,SDLK_D,SDLK_Q,SDLK_S,SDLK_E};
        control(s,pad[((y-286)/25)*3+(x-136)/16],save,quit);
    }
    if (x>=109 && x<=131 && y>=296 && y<=383)
        control(s,y<325 ? SDLK_F5 : y<354 ? SDLK_M : SDLK_F9,save,quit);
    if (s->state.party[2].maximum && x>=4 && x<52 && y>=312 && y<392) {
        s->inventory=2;
        s->selected=-1;
    }
    if (y>=301 && y<381 && ((x>=57 && x<105) || (x>=215 && x<263))) {
        if (stone_chain(s) || stone_lute(s) || stone_potion(s,x>160) || stone_ointment(s,x>160)) return;
        s->inventory=x>160;
        s->selected=-1;
    }
}

static bool capture(Stone *s,const char *path) {
    SDL_Surface *surface=SDL_CreateSurfaceFrom(320,400,SDL_PIXELFORMAT_ARGB8888,s->pixels,320*4);
    bool ok=surface && SDL_SavePNG(surface,path);
    SDL_DestroySurface(surface);
    return ok;
}

static bool exploring(const Stone *s) {
    return !s->create.step && !s->scroll_item && !s->handout && !s->state.village.npc && !s->state.woman && (s->state.party[0].hp || s->state.party[1].hp) && !s->state.line && (!s->state.seer || s->state.seer==381)
        && s->inventory<0 && !s->automap;
}

static bool motion_key(SDL_Keycode k) {
    return k==SDLK_W || k==SDLK_S || k==SDLK_A || k==SDLK_D || k==SDLK_Q || k==SDLK_E
        || k==SDLK_UP || k==SDLK_DOWN || k==SDLK_LEFT || k==SDLK_RIGHT;
}

static void held_input(Stone *s,double dt) {
    const bool *keys=SDL_GetKeyboardState(NULL);
    int forward=(keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP])
               -(keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]);
    int turn=(keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT])
            -(keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]);
    int strafe=keys[SDL_SCANCODE_E]-keys[SDL_SCANCODE_Q];
    if ((SDL_GetMouseState(NULL,NULL)&SDL_BUTTON_LMASK) && s->cursor_x>=136
        && s->cursor_x<184 && s->cursor_y>=286 && s->cursor_y<361) {
        int col=(s->cursor_x-136)/16-1,row=(s->cursor_y-286)/25;
        if (row==2) { if (col) strafe=col; else forward=-1; }
        else if (col) turn=col;
        else forward=1;
    }
    if (turn) stone_turn(s,turn*100*dt);
    if (forward || strafe) {
        double step=3.25*dt/hypot(forward,strafe);
        stone_walk(s,forward*step,strafe*step);
    }
}

static int play(Stone *s,bool movie,bool test,const char *save,bool accelerate,const char *settings) {
    SDL_Window *window=SDL_CreateWindow("MistEngine v0.3.0-beta.2 | Kingdoms in the Mist | Stone Prophet",960,720,SDL_WINDOW_RESIZABLE);
    if (!window) return 1;
    SDL_Renderer *renderer=accelerate ? SDL_CreateRenderer(window,NULL) : NULL;
    if (!renderer) renderer=SDL_CreateRenderer(window,"software");
    SDL_Texture *tex=renderer ? SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,
                              SDL_TEXTUREACCESS_STREAMING,320,400) : NULL;
    bool ok=tex && SDL_SetTextureScaleMode(tex,SDL_SCALEMODE_NEAREST)
                && SDL_SetRenderLogicalPresentation(renderer,640,480,SDL_LOGICAL_PRESENTATION_LETTERBOX);
    bool quit=false;
    if (ok && movie && test) {
        SDL_Event skip={.type=SDL_EVENT_KEY_DOWN};
        skip.key.key=SDLK_ESCAPE;
        SDL_PushEvent(&skip);
    }
    if (ok && movie) ok=stone_movie_play(&s->game,"CINE/OPEN.DFA",renderer,&quit);
    s->interactive=true;
    s->music=true;
    if (ok && !quit && !s->create.step) s->score=stone_world_score(s);
    Uint64 last=SDL_GetTicks(),start=last,verse_due=0;
    unsigned verse=0;
    unsigned frames=0,displayed=0;
    bool look=false,typing=false;
    bool creating=s->create.step!=PLAY;
    while (ok && !quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type==SDL_EVENT_QUIT || e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED) quit=true;
            if (e.type==SDL_EVENT_TEXT_INPUT) stone_name(s,e.text.text);
            if (e.type==SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                if (e.key.key==SDLK_F11) {
                    SDL_SetWindowFullscreen(window,!(SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN));
                } else if (e.key.key==SDLK_F2 && s->enhanced && !s->create.step) {
                    look=!look;
                    SDL_SetWindowRelativeMouseMode(window,look);
                } else if (!(s->smooth && exploring(s) && motion_key(e.key.key)))
                    control(s,e.key.key,save,&quit);
            }
            if (look && e.type==SDL_EVENT_MOUSE_MOTION && exploring(s)) {
                stone_turn(s,e.motion.xrel*.16);
                continue;
            }
            if (e.type==SDL_EVENT_MOUSE_MOTION && SDL_ConvertEventToRenderCoordinates(renderer,&e)) {
                s->cursor_x=(int)(e.motion.x*.5f);
                s->cursor_y=(int)(e.motion.y/1.2f);
            }
            if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN && SDL_ConvertEventToRenderCoordinates(renderer,&e)) {
                int x=(int)(e.button.x*.5f),y=(int)(e.button.y/1.2f);
                if (x<0 || y<0 || x>=320 || y>=400) continue;
                if (s->smooth && exploring(s) && x>=136 && x<184 && y>=286 && y<361) continue;
                click(s,x,y,e.button.button==SDL_BUTTON_RIGHT,save,&quit);
            }
        }
        if (typing!=(s->create.step==NAME)) {
            typing=s->create.step==NAME;
            if (typing) SDL_StartTextInput(window); else SDL_StopTextInput(window);
        }
        if (s->battle_movie || s->state.ending) {
            stone_silence(s->voice);
            s->voice=NULL;
            s->spoken=0;
            stone_score_stop(s->score);
            s->score=NULL;
            ok=stone_finale(s,renderer,&quit);
            if (!ok || quit) break;
            s->score=stone_world_score(s);
            last=SDL_GetTicks();
        }
        if (s->rays_movie || s->water_movie || s->ship_movie || s->slab_movie) {
            /* C+1b4af checks the ambient light table for the rescue. */
            bool day=s->state.hours>=4 && s->state.hours<=20;
            const char *member=day ? "CINE/WATER-D.DFA" : "CINE/WATER-N.DFA";
            if (s->slab_movie) member=day ? "CINE/SLAB-D.DFA" : "CINE/SLAB-N.DFA";
            if (s->ship_movie)
                member=stone_flag(&s->state,5) ? "CINE/SHIP2.DFA" : "CINE/SHIP1.DFA";
            if (s->rays_movie) member="CINE/RAYS.DFA";
            s->rays_movie=s->slab_movie=s->water_movie=s->ship_movie=false;
            stone_silence(s->voice);
            s->voice=NULL;
            s->spoken=0;
            stone_score_stop(s->score);
            s->score=NULL;
            if (!stone_movie_play(&s->game,member,renderer,&quit))
                stone_notice(s,"CINEMATIC UNAVAILABLE");
            if (!quit) s->score=stone_world_score(s);
            last=SDL_GetTicks();
        }
        if (creating && !s->create.step) {
            creating=false;
            stone_score_stop(s->score);
            s->score=NULL;
            ok=stone_movie_play(&s->game,"CINE/CGEN.DFA",renderer,&quit);
            if (!quit) s->score=stone_world_score(s);
            last=SDL_GetTicks();
        }
        Uint64 now=SDL_GetTicks();
        if (exploring(s)) {
            s->ticks+=fmin(250.,now-last)*.018;
            stone_tick(s,(unsigned)s->ticks);
            s->ticks-=floor(s->ticks);
        }
        if (s->smooth && exploring(s)) held_input(s,fmin(.08,(now-last)*.001));
        unsigned dialogue=s->state.woman ? 1000+s->state.woman : s->state.seer;
        if (s->state.line>=884 && s->state.line<=887) dialogue=s->state.line;
        if (s->state.village.npc) dialogue=2000+s->state.village.reply;
        if (s->state.village.npc==54) {
            if (verse!=dialogue || !s->spoken) {
                unsigned delay=stone_verse_delay(s);
                verse_due=delay ? now+delay*1000u/18 : 0;
                verse=dialogue;
            } else if (verse_due && now>=verse_due) {
                stone_village_choose(s,0);
                verse=0;
            }
            dialogue=2499;
        } else verse=0;
        if (s->spoken!=dialogue) {
            stone_silence(s->voice);
            s->voice=NULL;
            s->spoken=dialogue;
            if (s->state.village.reply && s->state.village.voice!=65535) s->voice=stone_speak(&s->game,s->state.village.voice);
            if (dialogue>=884 && dialogue<=887) s->voice=stone_speak(&s->game,300+dialogue-884);
            if (s->state.woman==LOST_INJURY) s->voice=stone_speak(&s->game,294);
            if (s->state.woman==LOST_MAP) s->voice=stone_speak(&s->game,295);
            if (s->state.woman==LOST_REPLY) s->voice=stone_speak(&s->game,296);
            if (s->state.woman==LOST_STAY) s->voice=stone_speak(&s->game,297);
            if (s->state.woman==LOST_ACCEPT) s->voice=stone_speak(&s->game,298);
            if (s->state.woman==LOST_TRAVEL) s->voice=stone_speak(&s->game,299);
            /* RES9/567 op 39 sets base 74. Op 2 supplies offsets 0,0,1. */
            if (s->spoken==373 || s->spoken==375 || s->spoken==377)
                s->voice=stone_speak(&s->game,s->spoken==377 ? 75 : 74);
        }
        stone_score_pump(s->score);
        stone_render(s);
        ok=SDL_UpdateTexture(tex,NULL,s->pixels,320*4) && SDL_RenderClear(renderer)
            && SDL_RenderTexture(renderer,tex,NULL,NULL);
        frames++;
        if (s->diagnostics) {
            char info[96];
            snprintf(info,sizeof info,"%u FPS   %llu ms   L%u  %d,%d",
                (unsigned)(1000.*frames/(1+now-start)),(unsigned long long)(now-last),
                s->state.level,(int)s->state.y,(int)s->state.x);
            SDL_SetRenderDrawColor(renderer,255,255,255,255);
            SDL_RenderDebugText(renderer,72,8,info);
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
        }
        ok=ok && SDL_RenderPresent(renderer);
        if (test && ++displayed==5) quit=true;
        last=now;
        if (now-start>1000) { start=now; frames=0; }
        SDL_Delay(16);
    }
    if (!test && ok) {
        uint8_t flags=(s->smooth ? 1 : 0) | (s->diagnostics ? 2 : 0);
        SDL_SaveFile(settings,&flags,1);
    }
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    return ok ? 0 : 1;
}

int stone_main(int argc,char **argv,const char *settings) {
    static Stone s;
    bool enhanced=false;
    const char *data="game-data",*save="Saves/expedition.sp9",*png=NULL,*route=NULL,*load=NULL;
    bool create=false,intro=false,smoke=false,bench=false,accelerate=false;
    for (int i=1;i<argc;i++) {
        if (!strcmp(argv[i],"--data") && i+1<argc) data=argv[++i];
        else if (!strcmp(argv[i],"--load") && i+1<argc) load=argv[++i];
        else if (!strcmp(argv[i],"--save") && i+1<argc) save=argv[++i];
        else if (!strcmp(argv[i],"--create")) create=true;
        else if (!strcmp(argv[i],"--intro")) intro=true;
        else if (!strcmp(argv[i],"--accelerate")) accelerate=true;
        else if (!strcmp(argv[i],"--smoke")) smoke=true;
        else if (!strcmp(argv[i],"--benchmark")) bench=true;
        else if (!strcmp(argv[i],"--enhanced")) enhanced=true;
        else if (!strcmp(argv[i],"--capture") && i+1<argc) png=argv[++i];
        else if (!strcmp(argv[i],"--route") && i+1<argc) route=argv[++i];
        else return 2;
    }
    s.enhanced=enhanced;
    int result=1;
    if (!SDL_Init(SDL_INIT_VIDEO)) goto done;
    if (!gd_open_stone(&s.game,data) || !stone_prepare(&s) || !(create ? stone_create(&s) : stone_start(&s))) goto done;
    if (load && (create || !stone_resume(&s,load))) {
        snprintf(s.game.error,sizeof s.game.error,"Unable to open the requested expedition");
        goto done;
    }
    bool quit=false;
    while (route && *route && !s.state.ending) {
        char c=*route++;
        if (s.create.step) {
            if (c=='+') stone_choose(&s,6);
            else if (c=='.') control(&s,SDLK_RETURN,save,&quit);
            else if (s.create.step==NAME) stone_name(&s,(char[]){c,0});
            else control(&s,(SDL_Keycode)c,save,&quit);
            continue;
        }
        if (exploring(&s) && motion_key((SDL_Keycode)c)) stone_tick(&s,6);
        if (c=='L' || c=='R') {
            int x,y;
            if (strspn(route,"0123456789")<6 || sscanf(route,"%3d%3d",&x,&y)!=2 || x>=320 || y>=400)
                goto done;
            route+=6;
            stone_render(&s);
            click(&s,x,y,c=='R',save,&quit);
        } else if (c==':') {if (exploring(&s)) stone_tick(&s,18);}
        else if (c=='f' && s.inventory>=0) click(&s,119,124,false,save,&quit);
        else if (c=='u' && s.inventory>=0) click(&s,130,345,true,save,&quit);
        else if (c=='p') {stone_render(&s);click(&s,132,200,true,save,&quit);}
        else if (c=='t') control(&s,SDLK_SPACE,save,&quit);
        else if ((c=='j' || c=='k' || c=='l') && s.inventory>=0)
            click(&s,90+20*(c-'j'),345,false,save,&quit);
        else if (c=='b') click(&s,150,345,false,save,&quit);
        else control(&s,c=='5' ? SDLK_F5 : c=='9' ? SDLK_F9 : (SDL_Keycode)c,save,&quit);
    }
    if (png || bench || route)
        printf("Level %u, grid %d %d, heading %.2f, seer %u, held %u\n",s.state.level,(int)s.state.y,(int)s.state.x,s.state.heading,s.state.seer,s.state.held);
    if (route && !s.create.step) {
        unsigned kills=0;
        for (unsigned j=0;j<SP_MAX_ITEMS;j++) kills+=s.state.foes[j].active && !s.state.foes[j].hp;
        printf("HP %u/%u %u/%u XP %u %u kills %u line %u water %u %u\n",
            s.state.party[0].hp,s.state.party[0].maximum,s.state.party[1].hp,s.state.party[1].maximum,
            s.state.party[0].xp[0],s.state.party[1].xp[0],kills,s.state.line,s.state.party[0].water,s.state.party[1].water);
    }
    if (route && !s.create.step) printf("Lost Woman %u, party size %u, companion HP %u\n",
        s.state.woman,s.state.party[2].maximum ? 3 : 2,s.state.party[2].hp);
    if (route && !s.create.step) printf("Muhar %u, delivered %u, gifts %u, village NPC %u reply %u\n",
        stone_flag(&s.state,67),stone_flag(&s.state,103),s.state.gifts.count,
        s.state.village.npc,s.state.village.reply);
    if (route && !s.create.step) {
        printf("Quest flags");
        for (unsigned i=0;i<256;i++) if (stone_flag(&s.state,i)) printf(" %u",i);
        putchar('\n');
    }
    if (route && stone_actor_count(s.state.level)) {
        printf("Doors %x plates %x mask %u status %u %u sack %02x foes",!s.state.level ? s.state.shrine_doors :
            s.state.level==11 ? s.state.excavation_doors : s.state.level==20 ? s.state.ra_doors :
            s.state.level==18 ? s.state.crypt_doors : s.state.level==30 ? s.state.royal_doors : s.state.level==13 ? s.state.lower_doors : s.state.level==14 ? s.state.set_doors : s.state.level==10 ? s.state.cat_doors : s.state.open_doors,stone_buttons(&s.state),
            s.state.party[0].items[17],s.state.affliction[0],s.state.affliction[1],s.state.sack_taken);
        for (unsigned i=0;i<stone_actor_count(s.state.level);i++) {
            StoneFoe *f=stone_actors(&s.state)+i;
            if (f->active && f->hp) printf(" %u:%.1f,%.1f=%u",i,f->x/65536.,f->y/65536.,f->hp);
        }
        puts("");
    }
    if (route && s.state.village.npc)
        printf("Page %u more %u voice %u\n",s.state.village.page,s.more,s.state.village.voice);
    if (png || bench) {
        stone_render(&s);
        result=png && !capture(&s,png);
        if (bench) {
            Uint64 start=SDL_GetTicksNS();
            for (int i=0;i<360;i++) { s.state.heading=i; stone_render(&s); }
            printf("Software rotation %.3f ms/frame\n",(SDL_GetTicksNS()-start)/360000000.);
        }
    } else {
        size_t length=0;
        uint8_t *prefs=SDL_LoadFile(settings,&length);
        s.smooth=prefs && length==1 ? (prefs[0]&1)!=0 : s.enhanced;
        s.diagnostics=prefs && length==1 && (prefs[0]&2);
        SDL_free(prefs);
        result=play(&s,intro,smoke,save,accelerate,settings);
    }
done:
    if (result) fprintf(stderr,"Stone Prophet: %s %s\n",s.game.error,SDL_GetError());
    stone_close(&s);
    /* The backing storage survives a return to the launcher. Its contents
       all belong to the closed session, including creator and audio state. */
    memset(&s,0,sizeof s);
    SDL_Quit();
    return result;
}
