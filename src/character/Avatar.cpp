// Avatar.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Avatar.h"
#include "FaceCue.h"
#include "AvatarFace.h"
#include "Boardwalk.h"

auto AvatarBase::prepare() -> void {
        auto R = [&](int j) { return rest[(size_t)j]; };
        static const int CHILD[AJ_COUNT] = { AJ_PELVIS, AJ_SPINE1, AJ_SPINE2, AJ_SPINE3, AJ_NECK, AJ_UARM_L, AJ_LARM_L, AJ_HAND_L, -1, AJ_UARM_R, AJ_LARM_R,
                                              AJ_HAND_R, -1, AJ_HEAD, -1, AJ_CALF_L, AJ_FOOT_L, AJ_BALL_L, -1, AJ_CALF_R, AJ_FOOT_R, AJ_BALL_R, -1 };
        for (int j = 0; j < AJ_COUNT; j++) tail[(size_t)j] = CHILD[j] >= 0 ? R(CHILD[j]) : R(j);
        tail[AJ_HEAD] = R(AJ_HEAD) + glm::vec3(0, height - R(AJ_HEAD).y, 0);
        tail[AJ_HAND_L] = R(AJ_HAND_L) + (R(AJ_HAND_L) - R(AJ_LARM_L)) * 0.45f; tail[AJ_HAND_R] = R(AJ_HAND_R) + (R(AJ_HAND_R) - R(AJ_LARM_R)) * 0.45f;
        tail[AJ_BALL_L] = R(AJ_BALL_L) + (R(AJ_BALL_L) - R(AJ_FOOT_L)) * 0.5f; tail[AJ_BALL_R] = R(AJ_BALL_R) + (R(AJ_BALL_R) - R(AJ_FOOT_R)) * 0.5f;
        // the chest's most forward point each side, between the middle of the back and the shoulders
        const AvatarMesh* b = find(AvatarPart::Body, "");
        float best[2] = { -1e9f, -1e9f };
        const float y0 = R(AJ_SPINE2).y, y1 = R(AJ_UARM_L).y, xs = std::fabs(R(AJ_UARM_L).x) * 0.8f;
        if (b) for (const AvatarVertex& v : b->v) {
            float ax = std::fabs(v.x);
            if (v.y < y0 || v.y > y1 || ax < 0.03f || ax > xs) continue;
            int sd = v.x > 0 ? 1 : 0;
            if (v.z > best[sd]) { best[sd] = v.z; apex[sd] = { v.x, v.y, v.z }; }
        }
        // the buttocks' most backward point each side, from a little above the hip joints to the top of the thighs
        float back[2] = { 1e9f, 1e9f };
        const float hy = R(AJ_THIGH_L).y, hx = std::fabs(R(AJ_THIGH_L).x) * 1.7f;
        if (b) for (const AvatarVertex& v : b->v) {
            float ax = std::fabs(v.x);
            if (v.y < hy - 0.17f || v.y > hy + 0.06f || ax < 0.025f || ax > hx) continue;
            int sd = v.x > 0 ? 1 : 0;
            if (v.z < back[sd]) { back[sd] = v.z; rear[sd] = { v.x, v.y, v.z }; }
        }
    }

auto AvatarLibrary::hairChoices(const AvatarBase* b) const -> std::vector<int> {
        std::vector<int> o; int none = -1;
        for (int i = 0; i < (int)hairIds.size(); i++) {
            if (hairIds[(size_t)i] == "None") { none = i; continue; }
            if (!b || b->find(AvatarPart::Hair, hairIds[(size_t)i])) o.push_back(i);
        }
        if (none >= 0) o.push_back(none);
        return o;
    }

auto AvatarLibrary::starterHair(Appearance& a) const -> void {
        static const char* WANT[] = { nullptr, nullptr, "VR1_8", "VR2_1" };
        if (a.avatar < 0 || a.avatar > 3 || !WANT[a.avatar]) return;
        const AvatarBase* b = base(a.avatar);
        for (int i = 0; i < (int)hairIds.size(); i++)
            if (hairIds[(size_t)i] == WANT[a.avatar] && b && b->find(AvatarPart::Hair, hairIds[(size_t)i])) { a.avHair = i; return; }
    }

auto AvatarLibrary::load(const std::string& dir) -> int {
        bases.clear(); hairIds.clear(); hairLabels.clear(); spriteNames.clear(); wear.clear(); shoes.clear();
        namespace fs = std::filesystem;
        toml::table t;
        try { t = toml::parse_file((fs::path(dir) / "avatars.toml").string()); } catch (...) { return 0; }
        if (auto* h = t["hairs"].as_array())
            for (auto& e : *h) if (auto* p = e.as_array(); p && p->size() >= 2) {
                hairIds.push_back(p->get(0)->value_or(std::string())); hairLabels.push_back(p->get(1)->value_or(std::string()));
            }
        // the face sprites
        sheet.load((fs::path(dir) / "face_sprites.png").string());
        if (auto* sp = t["sprites"].as_table()) {
            if (auto* k = (*sp)["keys"].as_table())
                for (auto& [key, v] : *k) if (auto* a = v.as_array(); a && a->size() == 3)
                    keyRgb.push_back({ key.str()[0], glm::ivec3(a->get(0)->value_or(0), a->get(1)->value_or(0), a->get(2)->value_or(0)) });
            for (auto& [set, v] : *sp) {
                auto* s = v.as_table(); if (!s || set.str() == "keys") continue;
                Set S; S.cw = (*s)["cell"][0].value_or(0); S.ch = (*s)["cell"][1].value_or(0); S.y = (*s)["y"].value_or(0);
                if (auto* n = (*s)["names"].as_array()) for (auto& e : *n) S.names.push_back(e.value_or(std::string()));
                spriteNames[std::string(set.str())] = S.names;
                if (set.str() == "eyes") {   // (the closed eyes are the blink, not a choice)
                    auto& v = spriteNames["eyes"]; v.erase(std::remove(v.begin(), v.end(), std::string("Closed")), v.end());
                }
                sets[std::string(set.str())] = S;
            }
        }
        spriteNames["eyes"].push_back("Boardwalk");
        spriteNames["irises"]={"Original","Sharp","Round","Wide","Tall iris","Heart","Slit","Star","Sparkle","Amber"};
        for (const auto& m:avatarFace::mouths)
            if (*m.rest) spriteNames["mouths"].push_back(m.name);
        if (auto* c = t["colours"].as_table())
            for (auto& [k, v] : *c) {
                std::string key(k.str());
                if (key.rfind("face_", 0) == 0) { if (auto* tb = v.as_table()) for (auto& [l, col] : *tb) faceCols[key.substr(5) + std::string(l.str())] = look::hex(col.value_or(std::string("#000000")).c_str()); }
                else if (key.rfind("layer_", 0) == 0) { if (auto* a = v.as_array()) for (size_t i = 0; i < 3 && i < a->size(); i++) layerSlots[key.substr(6)][i] = look::hex(a->get(i)->value_or(std::string("#000000")).c_str()); }
            }
        if (auto* w = t["wear"].as_table())
            for (auto& [name, v] : *w) {
                Wear W; auto* tb = v.as_table(); if (!tb) continue;
                W.accent = look::hex((*tb)["accent"].value_or(std::string("#ffffff")).c_str());
                if (auto* ps = (*tb)["presets"].as_array())
                    for (auto& e : *ps) if (auto* p = e.as_array(); p && p->size() >= 5) {
                        WearPreset P; P.name = p->get(0)->value_or(std::string());
                        for (int i = 0; i < 4; i++) P.c[i] = look::hex(p->get((size_t)i + 1)->value_or(std::string("#000000")).c_str());
                        W.presets.push_back(P);
                    }
                std::string n(name.str());
                if (W.keys.load((fs::path(dir) / ("wear_" + n + ".png")).string())) {   // a key per pixel: nearest of the five
                    static const int KEY[5][3] = { {0, 160, 255}, {0, 60, 140}, {255, 255, 255}, {0, 0, 0}, {255, 255, 0} };
                    W.key.resize((size_t)W.keys.w * W.keys.h);
                    for (size_t i = 0; i < W.key.size(); i++) {
                        int best = 0, bd = 1 << 30;
                        for (int k = 0; k < 5; k++) {
                            int e = std::abs(W.keys.px[i * 4] - KEY[k][0]) + std::abs(W.keys.px[i * 4 + 1] - KEY[k][1]) + std::abs(W.keys.px[i * 4 + 2] - KEY[k][2]);
                            if (e < bd) { bd = e; best = k; }
                        }
                        W.key[i] = (uint8_t)best;
                    }
                }
                wear[n] = std::move(W);
            }
        for (const char* s : avlook::SHOES) {
            if (std::string(s) == "None") continue;
            AvatarImage im; if (im.load((fs::path(dir) / (std::string("shoes_") + s + ".png")).string())) shoes[s] = std::move(im);
        }
        if (auto* bs = t["base"].as_array())
            for (auto& e : *bs) if (auto* b = e.as_table()) {
                AvatarBase B;
                B.id = (*b)["id"].value_or(std::string()); B.name = (*b)["name"].value_or(B.id);
                B.male = (*b)["male"].value_or(false); B.height = (float)(*b)["height"].value_or(1.7); B.shoeK = (float)(*b)["shoe_k"].value_or(1.0);
                if (auto* f = (*b)["face"].as_table()) {
                    B.faceW = (float)(*f)["w"].value_or(0.21); B.faceCx = (float)(*f)["cx"].value_or(0.0); B.faceCz = (float)(*f)["cz"].value_or(1.54);
                    if (auto* ey = (*f)["eyes"].as_array()) for (auto& q : *ey) if (auto* a = q.as_array(); a && a->size() == 2)
                        B.eyes.push_back({ (float)a->get(0)->value_or(0.0), (float)a->get(1)->value_or(0.0) });
                    B.mouth = { (float)(*f)["mouth"][0].value_or(0.0), (float)(*f)["mouth"][1].value_or(0.0) };
                    B.nose  = { (float)(*f)["nose"][0].value_or(0.0),  (float)(*f)["nose"][1].value_or(0.0) };
                }
                if (auto* p = (*b)["presets"].as_table())
                    for (auto& [k, v] : *p) if (auto* a = v.as_array()) for (auto& n : *a) B.presets[std::string(k.str())].push_back(n.value_or(std::string()));
                if (auto* p = (*b)["preset_labels"].as_table())
                    for (auto& [k, v] : *p) if (auto* a = v.as_array()) for (auto& n : *a) B.presetLabels[std::string(k.str())].push_back(n.value_or(std::string()));
                fs::path bd = fs::path(dir) / B.id;
                if (!readVav((bd / "avatar.vav").string(), B)) continue;
                {   // more hairstyles in their own file, when it's there (the SirLancelot pack's)
                    AvatarBase X;
                    if (readVav((bd / "hair_extra.vav").string(), X))
                        for (AvatarMesh& m : X.meshes) if (m.kind == AvatarPart::Hair) B.meshes.push_back(std::move(m));
                }
                for (auto& [k, names] : B.presets)
                    for (const std::string& n : names) {
                        std::string f = n; for (char& c : f) if (c == '+' || c == ' ') c = '_';
                        int w = 0, h = 0, ch = 0;
                        unsigned char* d = stbi_load((bd / ("layer_" + k + "_" + f + ".png")).string().c_str(), &w, &h, &ch, 1);
                        if (d && w == 256 && h == 256) B.layer[k + "/" + n].assign(d, d + 256 * 256);
                        if (d) stbi_image_free(d);
                    }
                // Derive indexed masks once per rig. Append only, keeping saved layer IDs.
                auto beachLayer=[&](std::string group, std::string source, std::string name,
                                    std::string label, bool mesh) {
                    auto original=B.layer.find(group+"/"+source);
                    if(original==B.layer.end()) return;
                    const auto& mask=original->second;
                    auto pixels=mask;
                    for(int y=0;y<256;y++) for(int x=0;x<256;x++) {
                        int i=y*256+x;
                        if(!mask[i]) continue;
                        bool edge=x==0 || x==255 || y==0 || y==255 ||
                                  !mask[i-1] || !mask[i+1] || !mask[i-256] || !mask[i+256];
                        bool thread=(x+y)%8==0 || (x-y)%8==0;
                        pixels[i]=mesh ? (edge || thread ? 1 : 0) : (edge ? 2 : 1);
                    }
                    B.layer[group+"/"+name]=std::move(pixels);
                    B.presets[group].push_back(name);
                    B.presetLabels[group].push_back(label);
                };
                beachLayer("legs","thigh","net","Fishnet stockings",true);
                beachLayer("legs","tights","net_tights","Fishnet tights",true);
                beachLayer("under","sports+briefs","surf","Surf two-piece",false);
                beachLayer("under","bandeau+high","reef","Reef bandeau",false);
                readHairBones((bd / "hair_bones.bin").string(), B);   // (optional: without it the hair stays on the head)
                for (const AvatarMesh& m : B.meshes)
                    if (m.kind == AvatarPart::Hair || m.kind == AvatarPart::Cap) {
                        AvatarImage im; if (im.load((bd / ("hair_" + m.name + ".png")).string())) B.hairKeys[m.name] = std::move(im);
                    }
                B.prepare();
                bases.push_back(std::move(B));
            }
        return (int)bases.size();
    }

auto AvatarLibrary::bodyTexture(const AvatarBase& b, const Appearance& a, std::vector<uint8_t>& out) const -> void {
        out.assign(256 * 256 * 4, 255);
        const std::vector<uint8_t>* L[3] = {};
        std::array<glm::u8vec3, 3> C[3];
        const int pick[3] = { a.avLegs, a.avUnder, a.avJeans };
        const glm::u8vec3 main[3] = { a.legColor, a.topColor, a.bottomColor };
        for (int l = 0; l < 3; l++) {
            const char* ln = avlook::LAYERS[l];
            auto pr = b.presets.find(ln);
            if (pr != b.presets.end() && pick[l] >= 0 && pick[l] < (int)pr->second.size()) {
                auto it = b.layer.find(std::string(ln) + "/" + pr->second[(size_t)pick[l]]);
                if (it != b.layer.end()) L[l] = &it->second;
            }
            auto s = layerSlots.find(ln);
            C[l] = s != layerSlots.end() ? s->second : std::array<glm::u8vec3, 3>{ glm::u8vec3(40), glm::u8vec3(200), glm::u8vec3(230) };
            C[l][0] = main[l];
            if(l==1 && (pick[l]==5 || pick[l]==6)) C[l][1]=a.style.trim;
            if (l == 2) { C[l][1] = scale(main[l], 0.58f); C[l][2] = toward(main[l], glm::u8vec3(255), 0.45f); }   // denim: its seams and fades
        }
        for (int i = 0; i < 256 * 256; i++) {
            glm::u8vec3 c = a.skin;
            for (int l = 0; l < 3; l++) if (L[l]) { uint8_t v = (*L[l])[(size_t)i]; if (v >= 1 && v <= 3) c = C[l][v - 1]; }
            out[(size_t)i * 4] = c.r; out[(size_t)i * 4 + 1] = c.g; out[(size_t)i * 4 + 2] = c.b; out[(size_t)i * 4 + 3] = 255;
        }
    }

auto AvatarLibrary::faceTexture(const AvatarBase& b, const Appearance& a, bool blink, int mouthShape, std::vector<uint8_t>& out, glm::ivec3 motion, int reaction) const -> void {
        out.assign((size_t)FR * FR * 4, 255);
        for (int i = 0; i < FR * FR; i++) { out[(size_t)i * 4] = a.skin.r; out[(size_t)i * 4 + 1] = a.skin.g; out[(size_t)i * 4 + 2] = a.skin.b; }
        std::map<std::string, glm::u8vec3> col = faceCols;
        col["eyesI"] = a.eyes; col["eyesD"] = scale(a.eyes, 0.42f); col["eyesH"] = toward(a.eyes, glm::u8vec3(255), 0.88f);
        if (a.makeupOn) col["eyesR"] = a.makeup;
        col["browsL"] = scale(a.hair, 0.62f); col["browsD"] = scale(a.hair, 0.38f);
        auto px = [&](glm::vec2 p) {
            return glm::vec2(((p.x - b.faceCx) / b.faceW + 0.5f) * FR, (1.0f - ((p.y - b.faceCz) / b.faceW + 0.5f)) * FR);
        };
        auto name = [&](const char* set, int i) -> std::string {
            auto it = spriteNames.find(set); if (it == spriteNames.end() || it->second.empty()) return {};
            return it->second[(size_t)std::clamp(i, 0, (int)it->second.size() - 1)];
        };
        const float eyeY = (float)a.eyeHeight * 0.5f;   // (the face's eye height setting: half a sprite pixel a step)
        const AvatarStyle& st = a.style;
        // Expression overrides leave the underlying face intact. Speech and blinks win.
        const int mood = reaction>0 && reaction<faceCue::Count ? reaction : std::clamp(st.mood,0,5);
        static constexpr int brows[] = {0,0,2,3,6,1,1,2,2,3,2,0}, mouths[] = {0,1,8,2,3,9,2,8,0,3,8,1};
        static_assert(std::size(brows)==faceCue::Count && std::size(mouths)==faceCue::Count);
        static constexpr int lifts[] = {0,-3,-1,1,3};
        auto resizeSprite=[](AvatarSprite src,int size,int tilt) {
            if (!size && !tilt) return src;
            AvatarSprite result=src;
            float scale=size==1 ? 0.8f : size==2 ? 1.2f : 1.f;
            float slope=tilt==1 ? -0.15f : tilt==2 ? 0.15f : tilt==3 ? -0.29f : tilt==4 ? 0.29f : 0.f;
            for (int y=0;y<src.h;y++) for (int x=0;x<src.w;x++) {
                float dx=x-0.5f*(src.w-1);
                int X=(int)std::round(dx/scale+0.5f*(src.w-1)), Y=y+(int)std::round(dx*slope);
                result.k[y*src.w+x]=(X<0 || X>=src.w || Y<0 || Y>=src.h) ? 0 : src.k[Y*src.w+X];
            }
            return result;
        };
        auto paint=[&](int x,int y,glm::u8vec3 rgb) {
            if (x<0 || x>=FR || y<0 || y>=FR) return;
            for (int c=0;c<3;c++) out[(y*FR+x)*4+c]=rgb[c];
        };
        const bool boardwalkEyes=a.avEyes==25 && !boardwalk::pack().faces.empty() && !st.irisDesign;
        // Source faces are mirrored half sprites. Offset the skin palette relative
        // to its base so the cheek shading survives skin tone changes.
        auto facePixel=[&](const AvatarImage& image,int x,int y,glm::u8vec3 iris) {
            auto* c=image.px.data()+4*(y*42+x);
            if(c[0]>160 && c[1]>100 && c[2]<211)
                return glm::u8vec3(glm::clamp(glm::ivec3(a.skin)+glm::ivec3(c[0],c[1],c[2])-glm::ivec3(232,211,188),glm::ivec3(0),glm::ivec3(255)));
            if(c[0]>80 && c[1]<70 && c[2]<70) return scale(iris,c[0]/234.f);
            return glm::u8vec3(c[0],c[1],c[2]);
        };
        for (const glm::vec2& e : b.eyes) {
            bool flip = e.x > 0; float side = flip ? 1.0f : -1.0f;
            glm::vec2 p = px(e); p.x += side * (1.f+st.eyeSpacing*2.f); p.y += eyeY;
            const auto tint = flip && st.splitEyes ? st.iris : a.eyes;
            if(boardwalkEyes) {
                int pose=blink || reaction==faceCue::Flinch ? 1 :
                         mood==faceCue::Happy ? 3 : mood==faceCue::Worried ? 4 :
                         mood==faceCue::Angry ? 5 : mood==faceCue::Surprised ? 2 : 0;
                auto& image=boardwalk::pack().eyes[pose];
                for(int y=2;y<46;++y) for(int x=1;x<40;++x) {
                    int X=int(p.x)+int(side)*(x-16)+(y>16?motion.x:0);
                    int Y=int(p.y)+y-29+(y<16?lifts[std::clamp(st.browLift,0,4)]-motion.z:motion.y);
                    auto c=facePixel(image,x,y,tint);
                    if(c!=a.skin) paint(X,Y,c);
                }
                continue;
            }
            col["eyesI"] = tint; col["eyesD"] = scale(tint, 0.42f);
            col["eyesH"] = toward(tint, glm::u8vec3(255), 0.88f);
            stamp(out, sprite("cheeks", name("cheeks", st.cheeks)), "cheeks", col, p.x, p.y+12, flip);
            if (st.marks && (!st.side || st.side == (flip ? 1 : 2))) {
                // Small pixel motifs relative to each base's eye sockets.
                auto dot = [&](int x, int y) {
                    static const int offset[]={0,-6,-3,3,6};
                    x+=offset[std::clamp(st.markX,0,4)];
                    y+=offset[std::clamp(st.markY,0,4)];
                    int X = (int)std::round(p.x + side*x), Y = (int)std::round(p.y)+y;
                    if (X<0 || X>=FR || Y<0 || Y>=FR) return;
                    for (int k=0;k<3;k++) out[4*(Y*FR+X)+k] = st.ink[k];
                };
                if (st.marks==1) {
                    for (int x=-6;x<=6;x+=3) dot(x,11+((x+7)*5)%4);
                    dot(-3,15); dot(5,14);
                } else if (st.marks==2) {
                    for (int j=0;j<18;j++) dot(7-j/2,7+j);
                    for (int j=3;j<17;j+=4) for (int k=-2;k<=2;k++) dot(7-j/2+k,7+j+k/2);
                } else if (st.marks==3) {
                    for (int j=-5;j<=5;j++) for (int x=-1;x<=1;x++) if (std::abs(j)<3 || !x) {
                        dot(j,14+x); dot(x,14+j);
                    }
                } else if (st.marks==4) {
                    for (int j=0;j<10;j++) for (int k=0;k<3;k++) {
                        dot(9-j,10+j/3+k); dot(8-j,16+j/3+k);
                    }
                } else { dot(5,12); dot(6,12); dot(6,13); }
            }
            auto brow=resizeSprite(sprite("brows", name("brows", mood ? brows[mood] : a.avBrows)),st.browWidth,0);
            if (st.browAngle || st.browWeight) {
                // Pad before tilting so the outer tips survive the rotation.
                int pad=2+brow.w/6;
                AvatarSprite shaped{brow.w,brow.h+2*pad,{}};
                shaped.k.resize(shaped.w*shaped.h);
                float slope=st.browAngle==1?-.14f:st.browAngle==2?.14f:st.browAngle==3?-.28f:st.browAngle==4?.28f:0.f;
                for(int x=0;x<brow.w;x++) for(int y=0;y<brow.h;y++) {
                    char c=brow.k[y*brow.w+x];
                    if (!c) continue;
                    int row=y+pad+int(std::round((x-.5f*(brow.w-1))*slope));
                    for(int i=0;i<=st.browWeight;i++) shaped.k[(row-i)*brow.w+x]=c;
                }
                brow=std::move(shaped);
            }
            int lift=0;
            if (reaction==faceCue::Grit) lift=flip?-2:-3;
            if (reaction==faceCue::Relief) lift=2;
            if (reaction==faceCue::Flinch) lift=-3;
            if (reaction==faceCue::Focus) lift=-1;
            if (reaction==faceCue::Tired) lift=-2;
            if (reaction==faceCue::Skeptical) lift=flip?4:-1;
            if (reaction==faceCue::Smug) lift=flip?-1:2;
            if (reaction==faceCue::Surprised) lift=4;
            if (reaction==faceCue::Worried) lift=2;
            if (reaction==faceCue::Angry) lift=-2;
            if (reaction==faceCue::Happy) lift=1;
            stamp(out, brow, "brows", col,
                  p.x + side, p.y - 13.0f - lift - motion.z + lifts[std::clamp(st.browLift,0,4)], flip);
            bool shut=blink || reaction==faceCue::Flinch;
            AvatarSprite eye = sprite("eyes", shut ? std::string("Closed") : name("eyes", a.avEyes==25 ? 8 : a.avEyes));
            if (!shut && st.irisDesign && st.irisDesign<9)
                avatarFace::transplant(eye,sprite("eyes",name("irises",st.irisDesign)),name("eyes",a.avEyes)=="Heart");
            eye=resizeSprite(eye,0,st.gaze);
            if (!shut && reaction && eye.h>1) {
                // Resample the lids and iris together before the gaze offset.
                float height=1.f;
                if (reaction==faceCue::Focus) height=flip?.59f:.83f;
                if (reaction==faceCue::Tired) height=.56f;
                if (reaction==faceCue::Grit) height=flip?.48f:.66f;
                if (reaction==faceCue::Relief) height=.65f;
                if (reaction==faceCue::Happy) height=.82f;
                if (reaction==faceCue::Angry) height=.72f;
                if (reaction==faceCue::Surprised) height=1.22f;
                if (reaction==faceCue::Smug) height=flip?.70f:.87f;
                if (reaction==faceCue::Skeptical) height=flip?1.04f:.64f;
                int rows=std::max(1,int(std::round(eye.h*height)));
                if (rows!=eye.h) {
                    AvatarSprite scaled{eye.w,rows,{}};
                    for(int row=0;row<rows;row++) {
                        int src=(2*row+1)*eye.h/(2*rows);
                        auto start=eye.k.begin()+src*eye.w;
                        scaled.k.insert(scaled.k.end(),start,start+eye.w);
                    }
                    eye=std::move(scaled);
                }
            }
            // the frame (the whites where the iris was), then the iris inside the whites
            AvatarSprite frame = eye, iris = eye;
            for (size_t i = 0; i < eye.k.size(); i++) {
                bool ir = eye.k[i] == 'I' || eye.k[i] == 'D' || eye.k[i] == 'H';
                frame.k[i] = ir ? 'W' : eye.k[i]; iris.k[i] = ir ? eye.k[i] : 0;
            }
            if (!blink && st.irisSize) {
                auto original=iris.k;
                int sumX=0,sumY=0,count=0;
                for (int i=0;i<(int)original.size();i++) if (original[i]) {
                    sumX+=i%eye.w; sumY+=i/eye.w; count++;
                }
                if (count) {
                    float cx=(float)sumX/count, cy=(float)sumY/count, scale=st.irisSize==1?1.32f:0.76f;
                    for (int i=0;i<(int)original.size();i++) if (frame.k[i]=='W') {
                        int X=(int)std::round(cx+(i%eye.w-cx)*scale);
                        int Y=(int)std::round(cy+(i/eye.w-cy)*scale);
                        iris.k[i]=X>=0 && X<eye.w && Y>=0 && Y<eye.h ? original[Y*eye.w+X] : 0;
                    }
                }
            }
            if (!blink && st.pupil) {
                int x0=eye.w, x1=-1, y0=eye.h, y1=-1;
                for (int i=0;i<(int)iris.k.size();i++) if (iris.k[i]) {
                    x0=std::min(x0,i%eye.w); x1=std::max(x1,i%eye.w);
                    y0=std::min(y0,i/eye.w); y1=std::max(y1,i/eye.w);
                }
                for (int y=y0;y<=y1;y++) for (int x=x0;x<=x1;x++) {
                    auto& key=iris.k[y*eye.w+x];
                    if (!key || key=='H') continue;
                    int dx=std::abs(2*x-x0-x1), dy=std::abs(2*y-y0-y1);
                    bool dark=st.pupil==1 ? dx<=1 : st.pupil==2 ? dx+dy<=5 : (dx<=1 || dy<=1);
                    key=dark ? 'D' : 'I';
                }
            }
            if(!shut && st.irisDesign==9) {
                // Quantize the source iris into tintable keys before gaze clipping.
                static const AvatarImage amber=[] {
                    AvatarImage image;
                    image.load("data/avatars/wardrobe/amber.png");
                    return image;
                }();
                int l=eye.w,r=-1,t=eye.h,bottom=-1;
                for(int y=0;y<eye.h;y++) for(int x=0;x<eye.w;x++) if(iris.k[y*eye.w+x]) {
                    l=std::min(l,x);r=std::max(r,x);t=std::min(t,y);bottom=std::max(bottom,y);
                }
                if(amber.ok()) {
                    for(int k=0;k<8;k++) col["eyes"+std::to_string(k)]=
                        glm::u8vec3(glm::mix(glm::vec3(31,24,46),glm::vec3(tint),k/7.f));
                    for(int y=t;y<=bottom;y++) for(int x=l;x<=r;x++) {
                        auto& key=iris.k[y*eye.w+x];
                        if(!key || key=='H' || (key=='D' && st.pupil)) continue;
                        int u=(2*(x-l)+1)*amber.w/(2*(r-l+1)),v=(2*(y-t)+1)*amber.h/(2*(bottom-t+1));
                        key=char('0'+amber.px[4*(v*amber.w+u)]/32);
                    }
                }
            }
            if (!blink && (motion.x || motion.y)) {
                // The second eye is mirrored at stamp time. Move both in screen space.
                const auto src=iris.k;
                for (int y=0;y<eye.h;y++) for (int x=0;x<eye.w;x++) {
                    int i=y*eye.w+x, u=x+(flip ? motion.x : -motion.x), v=y-motion.y;
                    iris.k[i]=frame.k[i]=='W' && u>=0 && u<eye.w && v>=0 && v<eye.h ? src[v*eye.w+u] : 0;
                }
            }
            stamp(out, frame, "eyes", col, p.x, p.y, flip);
            if (!shut) stamp(out, iris, "eyes", col, p.x, p.y, flip);
        }
        auto nose=sprite("noses", name("noses", st.nose));
        if (st.noseSize && nose.w && nose.h) {
            auto src=nose;
            nose.w=std::max(1,src.w+st.noseSize*2);
            nose.h=std::max(1,src.h+st.noseSize*2);
            nose.k.assign(nose.w*nose.h,0);
            if (st.noseSize<0) {
                // Preserve single-pixel marks when shrinking a sparse sprite.
                for (int y=0;y<src.h;y++) for (int x=0;x<src.w;x++) {
                    char key=src.k[y*src.w+x];
                    if (key) nose.k[(y*nose.h/src.h)*nose.w+x*nose.w/src.w]=key;
                }
            } else {
                for (int y=0;y<nose.h;y++) for (int x=0;x<nose.w;x++)
                    nose.k[y*nose.w+x]=src.k[((2*y+1)*src.h/(2*nose.h))*src.w+(2*x+1)*src.w/(2*nose.w)];
            }
        }
        stamp(out, nose, "noses", col, px(b.nose).x + 0.5f, px(b.nose).y - 1.0f, false);
        std::string m = name("mouths", mood ? mouths[mood] : a.avMouth);
        AvatarSprite mouth = sprite("mouths",m);
        for (const auto& design:avatarFace::mouths)
            if (m==design.name && (mouthShape || *design.rest))
                mouth=avatarFace::pose(design,mouthShape);
        if (reaction>0 && reaction<faceCue::Count) {
            // Broader silhouettes for short reactions. Keep the normal atlas unchanged.
            static constexpr const char* rests[]={
                "", "LL..........LL/.LL........LL./..LLLLLLLLLL../...LLLLLLLL...",
                "LLLLLLLLLLLL/LWWWWWWWWWWL/LLLLLLLLLLLL",
                "...LLLLLL.../.LLLLLLLLLL./LL........LL",
                "LLLLLL/LDDDDL/LDDDDL/LDDDDL/LRRRRL/LLLLLL",
                "..........LL/........LLL./LLLLLLLLLL../.LLLLLLL....",
                "LLLLLL....../..LLLLLLLL../......LLLLLL",
                ".LLLLLLLLLL./LLWWLWWLWWLL/LWWLWWLWWWLL/LLLLLLLLLL..",
                "LLLLLLLLLL", "LLLLLL/LLDDDDLL/LLRRRRLL/LLLLLL",
                "..LLLLLLLLLL../.LWWWWWWWWWWL./LWWWWLLWWWWWWL/LLLLLLLLLLLLLL",
                "LL........LL/.LLLLLLLLLL./...LLLLLL..."
            };
            static constexpr int designs[]={0,14,8,13,3,9,11,8,0,3,8,14};
            static_assert(std::size(rests)==faceCue::Count && std::size(designs)==faceCue::Count);
            auto design=avatarFace::mouths[designs[reaction]];
            design.rest=rests[reaction];
            mouth=avatarFace::pose(design,mouthShape);
        }
        glm::vec2 mp = px(b.mouth);
        // Taper from the sideburns towards the chin, leaving the lip sprites clear.
        if ((st.beard && !st.beard3D) || (st.moustache && !st.moustache3D)) {
            int cx=int(std::round(mp.x)),cy=int(std::round(mp.y));
            for (int y=-23;y<22;y++) for (int x=-47;x<=47;x++) {
                int d=std::abs(x),grain=(x*x+17*y+3*x+1024)%11;
                bool full=st.beard>=4;
                int edge=(st.beard==5?-2:full?1:5)-std::max(0,d-11)*(full?11:10)/10;
                if (st.beard==1) edge+=3;
                bool jaw=!st.beard3D && st.beard && y>=edge+grain/5 && d<=45 && (d>9 || y>=5);
                if (st.beard==2) jaw=jaw && d<14-y/4;
                if (st.beard==1) jaw=jaw && grain<4;
                int arch=-8+d*d/33;
                bool lip=!st.moustache3D && st.moustache && d<= (st.moustache==1?11:16) && y>=arch &&
                    y<arch+(st.moustache==1?2:6) && (d>=2 || y>=-5);
                if (!st.moustache3D && st.moustache==3 && d>=13 && d<22) lip=std::abs(y+1+(d-16)*(d-16)/5)<2;
                if (jaw || lip) {
                    auto tone=scale(st.facialTone(a.hair),grain<3?.74f:grain<8?.95f:1.12f);
                    if (!lip && st.beard==1) tone=toward(tone,a.skin,.45f);
                    paint(cx+x,cy+y,tone);
                }
            }
        }
        if(boardwalkEyes && a.avMouth==6 && !mouthShape && !mood && !st.lips) {
            auto& src=boardwalk::pack().eyes[0];
            for(int y=46;y<=54;y++) for(int x=0;x<=9;x++) for(int sign:{-1,1}) {
                auto c=facePixel(src,x,y,a.eyes);
                if(c!=a.skin) paint(int(mp.x)+sign*x,int(mp.y)+y-50,c);
            }
            return;
        }
        stamp(out, resizeSprite(mouth,st.lips,0), "mouths", col, mp.x, mp.y, false);
    }

auto AvatarLibrary::hairTexture(const AvatarBase& b, const std::string& mesh, glm::u8vec3 hair, AvatarImage& out) const -> void {
        auto it = b.hairKeys.find(mesh);
        if (it == b.hairKeys.end()) { out = AvatarImage(); return; }
        const AvatarImage& k = it->second;
        glm::u8vec3 c[4] = { hair, scale(hair, 0.72f), toward(hair, glm::u8vec3(255), 0.7f), scale(hair, 0.46f) };
        out.w = k.w; out.h = k.h; out.px.resize(k.px.size());
        for (size_t i = 0; i + 3 < k.px.size(); i += 4) {
            glm::u8vec3 v = c[std::min<int>(k.px[i], 3)];
            out.px[i] = v.r; out.px[i + 1] = v.g; out.px[i + 2] = v.b; out.px[i + 3] = k.px[i + 3];
        }
    }

auto AvatarLibrary::wearTexture(const std::string& name, int preset, AvatarImage& out, const AvatarStyle* style) const -> void {
        auto it = wear.find(name);
        if (it == wear.end() || !it->second.keys.ok()) { out = AvatarImage(); return; }
        const Wear& W = it->second;
        glm::u8vec3 c[5] = { glm::u8vec3(180), glm::u8vec3(120), glm::u8vec3(240), glm::u8vec3(20), W.accent };
        if (!W.presets.empty()) { const WearPreset& P = W.presets[(size_t)std::clamp(preset, 0, (int)W.presets.size() - 1)]; for (int i = 0; i < 4; i++) c[i] = P.c[i]; }
        out.w = W.keys.w; out.h = W.keys.h; out.px.resize((size_t)out.w * out.h * 4);
        if (style && style->fabric) {
            c[0]=style->cloth; c[1]=scale(c[0],0.65f); c[2]=toward(c[0],glm::u8vec3(255),0.35f);
            c[3]=scale(c[0],0.38f); c[4]=style->trim;
        }
        for (size_t i=0;i<W.key.size();i++) {
            const int key=W.key[i];
            glm::u8vec3 v=c[key];
            if (style && style->pattern && key<3) {
                int x=int(i%out.w), y=int(i/out.w);
                bool stripe=style->pattern==1 ? y%12<3 : style->pattern==2 ? (x/7+y/7)%2 :
                            style->pattern==3 ? (x+y)%16<4 : (x%16<2 || y%16<2);
                if (stripe) v=scale(style->trim,key==1 ? 0.65f : 1.0f);
            }
            for (int k=0;k<3;k++) out.px[4*i+k]=v[k];
            out.px[4*i+3]=255;
        }
    }

auto AvatarLibrary::sprite(const std::string& set, const std::string& name) const -> AvatarSprite {
        AvatarSprite s;
        auto it = sets.find(set); if (it == sets.end() || !sheet.ok()) return s;
        const Set& S = it->second;
        auto n = std::find(S.names.begin(), S.names.end(), name); if (n == S.names.end()) return s;
        int i = (int)(n - S.names.begin()), ox = (i % 8) * S.cw, oy = S.y + (i / 8) * S.ch;
        s.w = S.cw; s.h = S.ch; s.k.assign((size_t)S.cw * S.ch, 0);
        for (int y = 0; y < S.ch; y++) for (int x = 0; x < S.cw; x++) {
            int X = ox + x, Y = oy + y; if (X >= sheet.w || Y >= sheet.h) continue;
            const uint8_t* p = &sheet.px[((size_t)Y * sheet.w + X) * 4];
            if (p[3] < 128) continue;
            int bd = 1 << 30; char best = 0;
            for (const KeyRgb& k : keyRgb) { int e = std::abs(p[0] - k.c.r) + std::abs(p[1] - k.c.g) + std::abs(p[2] - k.c.b); if (e < bd) { bd = e; best = k.k; } }
            s.k[(size_t)y * S.cw + x] = best;
        }
        return s;
    }

auto AvatarLibrary::stamp(std::vector<uint8_t>& img, const AvatarSprite& sp, const char* set, const std::map<std::string, glm::u8vec3>& col,
                      float cx, float cy, bool flip) -> void {
        if (!sp.w) return;
        int x0 = (int)std::lround(cx - sp.w / 2.0f), y0 = (int)std::lround(cy - sp.h / 2.0f);
        for (int y = 0; y < sp.h; y++) for (int x = 0; x < sp.w; x++) {
            char k = sp.k[(size_t)y * sp.w + (flip ? sp.w - 1 - x : x)]; if (!k) continue;
            auto c = col.find(std::string(set) + k); if (c == col.end()) continue;
            int X = x0 + x, Y = y0 + y; if (X < 0 || Y < 0 || X >= FR || Y >= FR) continue;
            size_t j = ((size_t)Y * FR + X) * 4; img[j] = c->second.r; img[j + 1] = c->second.g; img[j + 2] = c->second.b; img[j + 3] = 255;
        }
    }

auto AvatarLibrary::readHairBones(const std::string& path, AvatarBase& B) -> bool {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        char magic[4]; f.read(magic, 4); if (!f || std::memcmp(magic, "VHB2", 4) != 0) return false;
        uint32_t ns = 0; f.read((char*)&ns, 4); if (ns > 64) return false;
        for (uint32_t i = 0; i < ns; i++) {
            uint8_t j[4]; float v[4]; f.read((char*)j, 4); f.read((char*)v, 16);
            if (j[0] < AJ_COUNT) B.hairSpheres.push_back({ (int)j[0], { v[0], v[1], v[2] }, v[3] });
        }
        uint32_t nr = 0; f.read((char*)&nr, 4); if (!f || nr > 1000) return false;
        for (uint32_t r = 0; r < nr; r++) {
            char name[32]; uint32_t np = 0, nc = 0;
            f.read(name, 32); f.read((char*)&np, 4); f.read((char*)&nc, 4);
            if (!f || nc > 64 || np > 1000000) return false;
            AvatarBase::HairRig R;
            for (uint32_t c = 0; c < nc; c++) {
                uint8_t k[4]; f.read((char*)k, 4);
                std::vector<glm::vec3> js(k[0]);
                for (auto& p : js) f.read((char*)&p, 12);
                R.chains.push_back(std::move(js));
            }
            uint32_t nl = 0; f.read((char*)&nl, 4); if (!f || nl > 256) return false;
            for (uint32_t l = 0; l < nl; l++) {
                uint8_t ab[4]; f.read((char*)ab, 4);
                if (ab[0] < nc && ab[1] < nc) R.links.push_back({ ab[0], ab[1] });
            }
            R.pts.resize(np); f.read((char*)R.pts.data(), (std::streamsize)np * 8);
            if (!f) return false;
            std::string n(name, strnlen(name, 32));
            const AvatarMesh* m = B.find(AvatarPart::Hair, n);
            int bones = 0; for (auto& c : R.chains) bones += (int)c.size() - 1;
            if (m && m->v.size() == np && bones <= AV_HAIR_BONES) B.hairRigs[n] = std::move(R);
        }
        return true;
    }

auto AvatarLibrary::readVav(const std::string& path, AvatarBase& B) -> bool {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        char magic[4]; f.read(magic, 4); if (std::memcmp(magic, "VAV1", 4) != 0) return false;
        uint32_t nj = 0; f.read((char*)&nj, 4); if (nj != AJ_COUNT) return false;
        for (uint32_t j = 0; j < nj; j++) {
            char name[24]; int32_t par; float p[3];
            f.read(name, 24); f.read((char*)&par, 4); f.read((char*)p, 12);
            B.parent[j] = par; B.rest[j] = { p[0], p[1], p[2] };
        }
        uint32_t nm = 0; f.read((char*)&nm, 4);
        for (uint32_t i = 0; i < nm && f; i++) {
            char name[32], tex[32]; uint8_t kind, pad[3]; uint32_t nv = 0, ni = 0;
            f.read(name, 32); f.read((char*)&kind, 1); f.read((char*)pad, 3); f.read(tex, 32); f.read((char*)&nv, 4); f.read((char*)&ni, 4);
            AvatarMesh m; m.name.assign(name, strnlen(name, 32)); m.tex.assign(tex, strnlen(tex, 32)); m.kind = (AvatarPart)kind;
            m.v.resize(nv); f.read((char*)m.v.data(), (std::streamsize)(nv * sizeof(AvatarVertex)));
            m.idx.resize(ni); f.read((char*)m.idx.data(), (std::streamsize)(ni * 4));
            B.meshes.push_back(std::move(m));
        }
        return (bool)f;
    }

auto avatarShape(const AvatarBase& b, const Appearance& a, AvatarShape& S) -> void {
    auto f = [](float v, float range) { return 1.0f + std::clamp(v, -1.0f, 1.0f) * range; };
    const float kTorso = f(a.avTorsoLen, 0.14f), kNeck = f(a.avNeck, 0.45f), kArmL = f(a.avArmLen, 0.12f), kLegL = f(a.avLegLen, 0.12f);
    const float kSh = f(a.shoulders, 0.16f);
    S.kHip = f(a.hips, 0.14f); S.kWaist = 1.f + .16f * std::clamp(a.avWaist,-1.f,3.5f); S.kArm = f(a.limbs, 0.3f); S.kLeg = f(a.avThighs, 0.25f);
    S.kChest = f(a.avChest, 0.14f); S.kBust = a.avatar <= 1 ? f(a.avBust, 0.6f) : 1.0f; S.kHead = f(a.head, 0.12f); S.kButt = f(a.avButt, 0.55f);
    const auto& R = b.rest;
    auto& J = S.rest; J = R;
    // top-down: each joint from its (moved) parent, its offset scaled as its bone's length (or width) changes
    auto from = [&](int j, int p, glm::vec3 k) { J[(size_t)j] = J[(size_t)p] + (R[(size_t)j] - R[(size_t)p]) * k; };
    const glm::vec3 one(1.0f);
    from(AJ_SPINE1, AJ_PELVIS, glm::vec3(kTorso)); from(AJ_SPINE2, AJ_SPINE1, glm::vec3(kTorso)); from(AJ_SPINE3, AJ_SPINE2, glm::vec3(kTorso));
    from(AJ_NECK, AJ_SPINE3, glm::vec3(1, 0.5f + 0.5f * kNeck, 1)); from(AJ_HEAD, AJ_NECK, glm::vec3(1, kNeck, 1));
    for (int L = 0; L < 2; L++) {
        int cl = L ? AJ_CLAV_L : AJ_CLAV_R, ua = L ? AJ_UARM_L : AJ_UARM_R, la = L ? AJ_LARM_L : AJ_LARM_R, ha = L ? AJ_HAND_L : AJ_HAND_R;
        int th = L ? AJ_THIGH_L : AJ_THIGH_R, ca = L ? AJ_CALF_L : AJ_CALF_R, fo = L ? AJ_FOOT_L : AJ_FOOT_R, ba = L ? AJ_BALL_L : AJ_BALL_R;
        from(cl, AJ_SPINE3, glm::vec3(kSh, 1, 1)); from(ua, cl, glm::vec3(kSh, 1, 1));
        from(la, ua, glm::vec3(kArmL)); from(ha, la, glm::vec3(kArmL));
        from(th, AJ_PELVIS, glm::vec3(S.kHip, 1, 1)); from(ca, th, glm::vec3(kLegL)); from(fo, ca, glm::vec3(kLegL)); from(ba, fo, one);
    }
    // the feet back on the ground: the whole body up (or down) by what the legs gained
    const float up = R[AJ_FOOT_L].y - J[AJ_FOOT_L].y;
    for (glm::vec3& p : J) p.y += up;
    for (int j = 0; j < AJ_COUNT; j++) S.dHead[(size_t)j] = J[(size_t)j] - R[(size_t)j];
    static const int CHILD[AJ_COUNT] = { AJ_PELVIS, AJ_SPINE1, AJ_SPINE2, AJ_SPINE3, AJ_NECK, AJ_UARM_L, AJ_LARM_L, AJ_HAND_L, -1, AJ_UARM_R, AJ_LARM_R,
                                          AJ_HAND_R, -1, AJ_HEAD, -1, AJ_CALF_L, AJ_FOOT_L, AJ_BALL_L, -1, AJ_CALF_R, AJ_FOOT_R, AJ_BALL_R, -1 };
    for (int j = 0; j < AJ_COUNT; j++) S.dTail[(size_t)j] = CHILD[j] >= 0 ? S.dHead[(size_t)CHILD[j]] : S.dHead[(size_t)j];
    const auto& style=a.style;
    S.bellyDepth=.12f*style.bellyDepth;
    S.faceForm=glm::vec3(style.jawWidth,style.chinShape,style.cheekFill)*.5f;
    S.noseScale=style.noseSize*.5f;
    S.faceUnit=0;
    if (b.faceW>0 && (S.faceForm!=glm::vec3(0) || S.noseScale!=0)) {
        if (const auto* face=b.find(AvatarPart::Face,"")) {
            float front=0;
            for (const auto& p:face->v) front=std::max(front,p.z);
            S.faceUnit=b.faceW*S.kHead;
            S.mouthAnchor=J[AJ_HEAD]+(glm::vec3(b.mouth.x,b.mouth.y,front)-R[AJ_HEAD])*S.kHead;
            S.noseHeight=(b.nose.y-b.mouth.y)/b.faceW;
        }
    }
    S.height = b.height + S.dHead[AJ_HEAD].y + (b.height - R[AJ_HEAD].y) * (S.kHead - 1.0f);
}

glm::vec3 AvatarShape::sculpt(glm::vec3 p) const {
    if (!faceUnit) return p;
    glm::vec3 q=(p-mouthAnchor)/faceUnit;
    if (q.y>.34f || q.y<-.52f || q.z<-.57f || std::abs(q.x)>.5f) return p;
    float x=std::abs(q.x);
    float coverage=glm::smoothstep(-.57f,-.29f,q.z)*(1-glm::smoothstep(.35f,.5f,x))
                  *glm::smoothstep(-.52f,-.35f,q.y);
    float jaw=faceForm.x*(1-glm::smoothstep(.01f,.21f,q.y))*glm::smoothstep(.045f,.2f,x);
    float chin=faceForm.y*(1-glm::smoothstep(-.13f,-.02f,q.y))*(1-glm::smoothstep(.12f,.26f,x));
    float cheek=faceForm.z*glm::smoothstep(.08f,.21f,x)*glm::smoothstep(-.045f,.105f,q.y)
               *(1-glm::smoothstep(.105f,.29f,q.y));
    float nose=noseScale*(1-glm::smoothstep(.02f,.115f,x))*(1-glm::smoothstep(.015f,.107f,std::abs(q.y-noseHeight)));
    glm::vec3 delta(q.x*(.22f*jaw+.32f*chin+.15f*cheek+.22f*nose),
                    .029f*chin+(q.y-noseHeight)*.24f*nose,
                    .034f*cheek+.04f*nose+.009f*chin);
    return p+delta*(faceUnit*coverage);
}

auto avatarMove(const AvatarBase& b, const AvatarShape& S, glm::vec3 p, const uint8_t bone[4], const uint8_t weight[4]) -> glm::vec3 {
    const auto& R = b.rest;
    float w[AJ_COUNT] = {};
    for (int i = 0; i < 4; i++) if (weight[i] && bone[i] < AJ_COUNT) w[bone[i]] += weight[i] / 255.0f;
    glm::vec3 q = p;
    // thicker or thinner arms and legs: away from or toward each limb bone's line, by its share
    for (int j : { AJ_UARM_L, AJ_LARM_L, AJ_UARM_R, AJ_LARM_R, AJ_THIGH_L, AJ_CALF_L, AJ_THIGH_R, AJ_CALF_R }) {
        if (w[j] <= 0.0f) continue;
        glm::vec3 a = R[(size_t)j], ab = b.tail[(size_t)j] - a;
        float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-8f), 0.0f, 1.0f);
        float k = (j == AJ_UARM_L || j == AJ_LARM_L || j == AJ_UARM_R || j == AJ_LARM_R) ? S.kArm : S.kLeg;
        q += (p - (a + ab * t)) * ((k - 1.0f) * w[j]);
    }
    // the waist: narrower or wider, most at the waist, less toward the chest
    const float wT = std::min(1.0f, w[AJ_PELVIS] + w[AJ_SPINE1] + w[AJ_SPINE2] + w[AJ_SPINE3]);
    const float waistY = R[AJ_SPINE1].y, shY = R[AJ_UARM_L].y, cz = R[AJ_SPINE2].z;
    if (wT > 0.0f && S.kWaist != 1.0f) {
        float fade = std::clamp(1.0f - (p.y - waistY) / std::max(shY - waistY, 0.05f) * 0.65f, 0.35f, 1.0f);
        if (p.y < waistY) fade = std::clamp(1.0f - (waistY - p.y) / 0.12f, 0.0f, 1.0f);   // (fading out to the hips)
        float extra=std::max(0.f,S.kWaist-1.16f);
        float growth=(S.kWaist-1.f-extra)*fade;
        // Spread the extended range across the abdomen, fading before the shoulders.
        float belly=extra*glm::smoothstep(waistY-.23f,waistY-.035f,p.y)*
            (1.f-glm::smoothstep(waistY+.06f,shY,p.y));
        q.x *= 1.f + (growth+belly)*wT;
        q.z = cz + (q.z-cz)*(1.f+(.6f*growth+belly)*wT)+.045f*belly*wT;
    }
    // Project only the front abdomen. Use the same rest-space mask on clothing.
    if (wT>0 && S.bellyDepth!=0) {
        float band=glm::smoothstep(waistY-.20f,waistY-.02f,p.y)*
                   (1.f-glm::smoothstep(waistY+.025f,shY,p.y));
        q.z+=std::max(0.f,q.z-cz)*band*S.bellyDepth*wT;
    }
    // the hips: wider round the hip joints' height
    if (S.kHip != 1.0f) {
        const float hipY = R[AJ_THIGH_L].y, wh = std::min(1.0f, w[AJ_PELVIS] + w[AJ_THIGH_L] + w[AJ_THIGH_R] + w[AJ_SPINE1] * 0.5f);
        float g = std::exp(-((p.y - hipY) * (p.y - hipY)) / (0.11f * 0.11f));
        q.x *= 1.0f + (S.kHip - 1.0f) * 0.8f * g * wh;
    }
    // the chest: a bigger or smaller ribcage (every base), widest round the middle of the chest, fading to the waist and neck
    if (S.kChest != 1.0f) {
        const float wr = std::min(1.0f, w[AJ_SPINE2] + w[AJ_SPINE3] + w[AJ_CLAV_L] + w[AJ_CLAV_R] + w[AJ_SPINE1] * 0.4f);
        const float cy = (R[AJ_SPINE3].y + R[AJ_SPINE2].y) * 0.5f, ax = R[AJ_SPINE3].z;
        float g = std::exp(-((p.y - cy) * (p.y - cy)) / (0.13f * 0.13f)) * wr;
        q.x *= 1.0f + (S.kChest - 1.0f) * g;
        q.z = ax + (q.z - ax) * (1.0f + (S.kChest - 1.0f) * g);
    }
    // the bust (the women): fuller or flatter, round each side's front point
    if (S.kBust != 1.0f) {
        const float wc = std::min(1.0f, w[AJ_SPINE2] + w[AJ_SPINE3] + w[AJ_CLAV_L] + w[AJ_CLAV_R] + w[AJ_SPINE1] * 0.5f);
        for (const glm::vec3& ap : b.apex) {
            if (ap == glm::vec3(0.0f)) continue;
            glm::vec3 d = p - ap; float g = std::exp(-glm::dot(d, d) / (0.075f * 0.075f));
            if (p.z < ap.z - 0.09f) g = 0.0f;                       // (the front of the chest only)
            glm::vec3 c = ap - glm::vec3(0, 0.01f, 0.06f);
            q += (p - c) * ((S.kBust - 1.0f) * g * wc);
        }
    }
    // the buttocks: fuller or flatter, round each side's backmost point
    if (S.kButt != 1.0f) {
        const float wb = std::min(1.0f, w[AJ_PELVIS] + w[AJ_THIGH_L] + w[AJ_THIGH_R] + w[AJ_SPINE1] * 0.5f);
        for (const glm::vec3& ap : b.rear) {
            if (ap == glm::vec3(0.0f)) continue;
            glm::vec3 d = p - ap; d.y *= 0.85f; float g = std::exp(-glm::dot(d, d) / (0.085f * 0.085f));
            if (p.z > ap.z + 0.10f) g = 0.0f;                       // (the back only)
            glm::vec3 c = ap + glm::vec3(0, 0.0f, 0.07f);
            q += (p - c) * ((S.kButt - 1.0f) * g * wb);
        }
    }
    // the head: bigger or smaller round its joint (the face, the hair and the cap with it)
    if (S.kHead != 1.0f) {
        float wh = std::min(1.0f, w[AJ_HEAD] + w[AJ_NECK] * 0.3f);
        q = R[AJ_HEAD] + (q - R[AJ_HEAD]) * (1.0f + (S.kHead - 1.0f) * wh);
    }
    // the lengths and widths: each point moves as its bones' joints did, along the bone by how far down it it is
    glm::vec3 d(0.0f);
    for (int j = 0; j < AJ_COUNT; j++) {
        if (w[j] <= 0.0f) continue;
        glm::vec3 a = R[(size_t)j], ab = b.tail[(size_t)j] - a;
        float t = glm::dot(ab, ab) > 1e-8f ? std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        d += (S.dHead[(size_t)j] * (1.0f - t) + S.dTail[(size_t)j] * t) * w[j];
    }
    return q + d;
}

Appearance avatarOutfit(Appearance a,const std::vector<GearLook>& gear) {
    auto& s=a.style;
    if((s.outer==8 || s.outer==13 || s.lower==6) && boardwalk::pack().faces.empty()) {
        if(s.outer==8 || s.outer==13) s.outer=1;
        if(s.lower==6) s.lower=1;
    }
    for (const auto& item:gear) {
        const auto& id=item.shape;
        if (item.hidesHair()) {
            s.cut=s.fringe=s.locks=s.extension=s.crest=s.earrings=s.ears=0;
        } else if (id=="jerkin" || id=="mail" || id=="cuirass") {
            s.suit=s.outer=s.arms=s.sleevesL=s.sleevesR=s.collar=s.belt=0;
            a.avTop=0;
        } else if (id=="gauntlets") {
            s.gloves=s.wristL=s.wristR=s.sleevesL=s.sleevesR=0;
        } else if (id=="greaves") {
            s.gaiters=s.cuffL=s.cuffR=s.lower=0;
            a.avWarmers=a.avBottom=0;
        } else if (id=="boots") {
            a.avShoes=a.avWarmers=s.gaiters=s.cuffL=s.cuffR=0;
        } else if (id=="pack") s.wings=0;
    }
    return a;
}

void avatarEquip(const AvatarBase& base,const AvatarShape& shape,CharacterModel& m,const std::vector<GearLook>& gear) {
    if (gear.empty()) return;
    auto f=m.fit;
    const auto& j=shape.rest;
    float k=m.avatarK;
    auto len=[&](int bone){return k*glm::length(j[bone+1]-j[bone]);};
    f.s=m.heightIn/68.f;
    f.pelvH=(j[AJ_SPINE1].y-j[AJ_PELVIS].y)*k;
    f.torsoH=(j[AJ_NECK].y-j[AJ_SPINE1].y)*k;
    f.bellyTop=.32f*f.torsoH;
    f.shoulderW=k*std::abs(j[AJ_UARM_L].x-j[AJ_UARM_R].x);
    f.uArmL=len(AJ_UARM_L); f.fArmL=len(AJ_LARM_L);
    f.thighL=len(AJ_THIGH_L); f.shinL=len(AJ_CALF_L);
    f.footH=j[AJ_FOOT_L].y*k;
    f.waistW=f.hipW=f.torsoD=f.pelvD=.15f*k;
    f.uArmT=f.fArmT=f.shinT=.072f*k;
    f.thighT=.11f*k;
    f.chestR=0;
    float headY=0,headX=0,headFront=-1,headBack=1;
    for (auto part:{AvatarPart::Body,AvatarPart::Face}) {
        auto* mesh=base.find(part,"");
        if (!mesh) continue;
        for (auto& v:mesh->v) {
            int b=v.bone[0];
            auto p=shape.sculpt(avatarMove(base,shape,{v.x,v.y,v.z},v.bone,v.weight));
            if (b==AJ_HEAD || part==AvatarPart::Face) {
                auto d=p-j[AJ_HEAD];
                headY=std::max(headY,d.y); headX=std::max(headX,std::abs(d.x));
                headFront=std::max(headFront,d.z); headBack=std::min(headBack,d.z);
            } else if (b<=AJ_SPINE3) {
                auto d=(p-j[AJ_SPINE1])*k;
                if (d.y<f.torsoH*.39f) f.waistW=std::max(f.waistW,std::abs(d.x)*2.06f);
                if (d.y<0) {
                    f.hipW=std::max(f.hipW,std::abs(d.x)*2.f);
                    f.pelvD=std::max(f.pelvD,std::abs(d.z)*2.f);
                } else f.torsoD=std::max(f.torsoD,std::abs(d.z)*2.04f);
            } else if (b==AJ_UARM_L || b==AJ_LARM_L || b==AJ_CALF_L || b==AJ_THIGH_L) {
                auto axis=glm::normalize(j[b+1]-j[b]);
                auto d=p-j[b];
                float u=glm::dot(d,axis);
                if (u<.015f || u>.95f*len(b)/k) continue;
                float& width=b==AJ_UARM_L?f.uArmT:b==AJ_LARM_L?f.fArmT:b==AJ_CALF_L?f.shinT:f.thighT;
                width=std::max(width,2*k*glm::length(d-u*axis));
            }
        }
    }
    // Joint blends near the armpit can include torso vertices. Limit
    // their influence on sleeve and plate diameters using bone lengths.
    f.uArmT=std::min(f.uArmT,.36f*f.uArmL);
    f.fArmT=std::min(f.fArmT,.33f*f.fArmL);
    f.shinT=std::min(f.shinT,.32f*f.shinL);
    f.thighT=std::min(f.thighT,.44f*f.thighL);
    f.shoulderW*=1.13f;
    f.waistW=std::max(f.waistW,.67f*f.shoulderW);
    f.hipW=std::max(f.hipW,.76f*f.shoulderW);
    f.pelvD=std::max(f.pelvD,.52f*f.hipW);
    f.chestR=.24f*f.torsoD;
    f.hipW=std::max(f.hipW,2.f*std::abs(j[AJ_THIGH_L].x)*k+f.thighT);
    f.waistW=std::max(f.waistW,.77f*f.hipW);
    f.pelvD=std::max(f.pelvD,.65f*f.hipW);
    f.hw=headX*k*2.f;
    f.hd=(headFront-headBack)*k;
    f.hh=headY*k;
    m.parts=CharacterModel::gearParts(f,gear,true);
    float eyeY=base.eyes.empty()?0:(base.eyes.front().y-base.rest[AJ_HEAD].y)*shape.kHead*k;
    // Keep the band clear of the brow without lifting the entire crown.
    bool helmet=std::any_of(gear.begin(),gear.end(),[](const GearLook& g){return g.shape=="helmet";});
    float band=helmet?.5f:.62f;
    float raise=std::max((.715f-band)*f.hh,eyeY+.14f*f.hh+.5f*f.s-band*f.hh);
    for (auto& v:m.parts[B_HEAD]) {
        v.z+=.5f*(headFront+headBack)*k;
        v.y+=raise*(1.f-glm::smoothstep(band*f.hh,1.18f*f.hh,v.y));
    }
}

auto avatarFitModel(const AvatarBase& b, const AvatarShape& S, CharacterModel& m, float lift) -> void {
    const float H = m.heightIn, k = H / std::max(S.height, 0.5f);   // inches a metre
    auto J = [&](int j) { return S.rest[(size_t)j] * k; };
    const float thighL = glm::length(J(AJ_CALF_L) - J(AJ_THIGH_L)), shinL = glm::length(J(AJ_FOOT_L) - J(AJ_CALF_L));
    const float footY = J(AJ_FOOT_L).y + lift;
    const float hipUp = J(AJ_THIGH_L).y - J(AJ_PELVIS).y;
    const float rootY = footY + shinL + thighL - hipUp;
    glm::vec3 pel = J(AJ_PELVIS);
    m.bones[B_ROOT]  = { -1, { pel.x, rootY, pel.z } };
    m.bones[B_SPINE] = { B_ROOT, J(AJ_SPINE1) - J(AJ_PELVIS) };
    m.bones[B_HEAD]  = { B_SPINE, J(AJ_HEAD) - J(AJ_SPINE1) };
    for (int sx : { -1, 1 }) {
        bool L = sx > 0;
        int ua = L ? AJ_UARM_L : AJ_UARM_R, la = L ? AJ_LARM_L : AJ_LARM_R, ha = L ? AJ_HAND_L : AJ_HAND_R;
        int th = L ? AJ_THIGH_L : AJ_THIGH_R;
        m.bones[L ? B_SHOULDER_L : B_SHOULDER_R] = { B_SPINE, J(ua) - J(AJ_SPINE1) };
        m.bones[L ? B_ELBOW_L : B_ELBOW_R]       = { L ? B_SHOULDER_L : B_SHOULDER_R, { 0, -glm::length(J(la) - J(ua)), 0 } };
        m.bones[L ? B_WRIST_L : B_WRIST_R]       = { L ? B_ELBOW_L : B_ELBOW_R, { 0, -glm::length(J(ha) - J(la)), 0 } };
        m.bones[L ? B_HIP_L : B_HIP_R]           = { B_ROOT, J(th) - J(AJ_PELVIS) };
        m.bones[L ? B_KNEE_L : B_KNEE_R]         = { L ? B_HIP_L : B_HIP_R, { 0, -thighL, 0 } };
        m.bones[L ? B_ANKLE_L : B_ANKLE_R]       = { L ? B_KNEE_L : B_KNEE_R, { 0, -shinL, 0 } };
    }
    m.rootHeight = rootY; m.footHeight = footY; m.thighLen = thighL; m.shinLen = shinL;
    m.avatarK = k; m.avatarLift = lift;
    for (auto& p : m.parts) p.clear();   // (nothing of the built body is drawn)
}

auto avatarSkin(const AvatarShape& S, const CharacterModel& m, const std::array<glm::mat4, BONE_COUNT>& W,
                       std::array<glm::mat4, AJ_COUNT>& out) -> void {
    const float k = m.avatarK;
    auto J = [&](int j) { return S.rest[(size_t)j] * k; };
    const float s = glm::length(glm::vec3(W[B_ROOT][0]));
    auto rot = [&](int bone) { return glm::normalize(glm::quat_cast(glm::mat3(W[(size_t)bone]) / std::max(s, 1e-6f))); };
    auto pos = [&](int bone) { return glm::vec3(W[(size_t)bone][3]); };
    // the base's A-pose lined up on the body's rest (arms and legs straight down)
    auto align = [&](int from, int to) {
        glm::vec3 d = glm::normalize(J(to) - J(from)), down(0, -1, 0);
        float c = glm::dot(d, down);
        if (c > 0.9999f) return glm::quat(1, 0, 0, 0);
        glm::vec3 ax = glm::cross(d, down);
        if (glm::length(ax) < 1e-6f) ax = glm::vec3(0, 0, 1);
        return glm::angleAxis(std::acos(std::clamp(c, -1.0f, 1.0f)), glm::normalize(ax));
    };
    std::array<glm::quat, AJ_COUNT> R; std::array<glm::vec3, AJ_COUNT> P;
    const glm::quat qr = rot(B_ROOT), qs = rot(B_SPINE), qh = rot(B_HEAD);
    R[AJ_ROOT] = qr; R[AJ_PELVIS] = qr;
    R[AJ_SPINE1] = glm::slerp(qr, qs, 0.35f); R[AJ_SPINE2] = glm::slerp(qr, qs, 0.7f); R[AJ_SPINE3] = qs;
    R[AJ_NECK] = glm::slerp(qs, qh, 0.5f); R[AJ_HEAD] = qh;
    P[AJ_ROOT] = pos(B_ROOT); P[AJ_PELVIS] = pos(B_ROOT); P[AJ_SPINE1] = pos(B_SPINE); P[AJ_HEAD] = pos(B_HEAD);
    auto chain = [&](int j, int from) { P[(size_t)j] = P[(size_t)from] + s * (R[(size_t)from] * (J(j) - J(from))); };
    chain(AJ_SPINE2, AJ_SPINE1); chain(AJ_SPINE3, AJ_SPINE2); chain(AJ_NECK, AJ_SPINE3);
    for (int sx : { -1, 1 }) {
        bool L = sx > 0;
        int cl = L ? AJ_CLAV_L : AJ_CLAV_R, ua = L ? AJ_UARM_L : AJ_UARM_R, la = L ? AJ_LARM_L : AJ_LARM_R, ha = L ? AJ_HAND_L : AJ_HAND_R;
        int th = L ? AJ_THIGH_L : AJ_THIGH_R, ca = L ? AJ_CALF_L : AJ_CALF_R, fo = L ? AJ_FOOT_L : AJ_FOOT_R, ba = L ? AJ_BALL_L : AJ_BALL_R;
        R[(size_t)cl] = qs; chain(cl, AJ_SPINE3);
        const glm::quat aUa = align(ua, la), aLa = align(la, ha), aTh = align(th, ca), aCa = align(ca, fo);
        R[(size_t)ua] = rot(L ? B_SHOULDER_L : B_SHOULDER_R) * aUa; P[(size_t)ua] = pos(L ? B_SHOULDER_L : B_SHOULDER_R);
        R[(size_t)la] = rot(L ? B_ELBOW_L : B_ELBOW_R) * aLa;       P[(size_t)la] = pos(L ? B_ELBOW_L : B_ELBOW_R);
        R[(size_t)ha] = rot(L ? B_WRIST_L : B_WRIST_R) * aLa;       P[(size_t)ha] = pos(L ? B_WRIST_L : B_WRIST_R);
        R[(size_t)th] = rot(L ? B_HIP_L : B_HIP_R) * aTh;           P[(size_t)th] = pos(L ? B_HIP_L : B_HIP_R);
        R[(size_t)ca] = rot(L ? B_KNEE_L : B_KNEE_R) * aCa;         P[(size_t)ca] = pos(L ? B_KNEE_L : B_KNEE_R);
        R[(size_t)fo] = rot(L ? B_ANKLE_L : B_ANKLE_R) * aCa;       P[(size_t)fo] = pos(L ? B_ANKLE_L : B_ANKLE_R);
        R[(size_t)ba] = R[(size_t)fo]; chain(ba, fo);
    }
    for (int j = 0; j < AJ_COUNT; j++) {
        glm::mat4 M = glm::translate(glm::mat4(1.0f), P[(size_t)j]) * glm::mat4_cast(R[(size_t)j]);
        M = glm::scale(M, glm::vec3(s * k));                       // (metres at rest → inches → the world)
        out[(size_t)j] = glm::translate(M, -S.rest[(size_t)j]);
    }
}
