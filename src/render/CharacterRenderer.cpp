// CharacterRenderer.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "CharacterRenderer.h"
#include "../character/Wardrobe.h"

auto uploadPartMesh(const std::vector<PartVertex>& v, GLuint& vao, GLuint& vbo) -> void {
    if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(PartVertex)), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PartVertex), (void*)offsetof(PartVertex, x));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, sizeof(PartVertex), (void*)offsetof(PartVertex, nx));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PartVertex), (void*)offsetof(PartVertex, r));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(PartVertex), (void*)offsetof(PartVertex, a));
    glEnableVertexAttribArray(3);
    glBindVertexArray(0);
}

auto Character::setAppearance(const Appearance& a, HairMesh mode, bool force,
                       const std::vector<GearLook>& gear) -> void {
        if (!force && built && a == look && mode == hairMode && gear == wearing &&
            (!a.isAvatar() || (clothingRevision==gClothing.revision && hairRevision==gHairProfiles.revision))) return;
        clothingRevision=gClothing.revision;
        hairRevision=gHairProfiles.revision;
        look = a;
        hairMode = mode;
        wearing = gear;
        model = CharacterModel::build(a, mode, a.isAvatar() ? nullptr : &wearing);
        avBase = a.isAvatar() ? gAvatars.base(a.avatar) : nullptr;   // (no avatar data: the built body)
        if (avBase) { avatarShape(*avBase, a, avShape); avatarFitModel(*avBase, avShape, model, avatarLift(*avBase, avShape, avatarOutfit(a,wearing), model.heightIn));
            avatarEquip(*avBase,avShape,model,wearing);
        }
        upload();
        built = true;
    }

auto Character::avatarLift(const AvatarBase& b, const AvatarShape& S, const Appearance& a, float heightIn) -> float {
        if (a.avShoes <= 0) return 0.0f;
        const AvatarMesh* m = b.find(AvatarPart::Shoes, avlook::SHOES[a.avShoes]);
        if (!m) return 0.0f;
        float lo = 0.0f;
        for (const AvatarVertex& v : m->v) lo = std::min(lo, avatarMove(b, S, { v.x, v.y, v.z }, v.bone, v.weight).y);
        return -lo * heightIn / std::max(S.height, 0.5f);
    }

auto Character::setHeldModel(const std::string& which) -> void {
        if (which == heldKind && heldFor == model.heightIn && heldMode == hairMode && heldGen == gHeldModels.generation()) return;
        heldKind = which; heldFor = model.heightIn; heldMode = hairMode; heldGen = gHeldModels.generation();
        const HeldModelDef* d = which.empty() ? nullptr : gHeldModels.find(which);
        std::vector<PartVertex> v = d ? d->mesh(model, hairMode) : std::vector<PartVertex>();
        heldCount = (GLsizei)v.size();
        if (heldCount) uploadPartMesh(v, heldVao, heldVbo);
    }

auto Character::setOffhandModel(const std::string& which) -> void {
        if (which == offKind && offFor == model.heightIn && offMode == hairMode && offGen == gHeldModels.generation()) return;
        offKind = which; offFor = model.heightIn; offMode = hairMode; offGen = gHeldModels.generation();
        const HeldModelDef* d = which.empty() ? nullptr : gHeldModels.find(which);
        std::vector<PartVertex> v = d ? d->mesh(model, hairMode) : std::vector<PartVertex>();
        for (PartVertex& p : v) { p.x = -p.x; p.nx = (int8_t)-p.nx; }
        for (size_t i = 0; i + 2 < v.size(); i += 3) std::swap(v[i + 1], v[i + 2]);   // keep the winding
        offCount = (GLsizei)v.size();
        if (offCount) uploadPartMesh(v, offVao, offVbo);
    }

auto Character::avTexture(GLuint t, int w, int h, const uint8_t* px) -> GLuint {
        if (!t) glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);   // (the pixel look)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        return t;
    }

GLuint Character::avFaceNow() const {
    bool closed=blinking();
    int mouth=mouthShape(), slot=(closed ? FaceComposer::MOUTHS : 0)+mouth;
    auto motion=expression.pixels;
    if (closed) motion.x=motion.y=0;
    if (cachedMotion[slot]!=motion || cachedReaction[slot]!=reaction) {
        std::vector<uint8_t> px;
        gAvatars.faceTexture(*avBase,look,closed,mouth,px,motion,reaction);
        cachedReaction[slot]=reaction;
        glBindTexture(GL_TEXTURE_2D,avFace[slot]);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,AvatarLibrary::FR,AvatarLibrary::FR,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
        cachedMotion[slot]=motion;
    }
    return avFace[slot];
}

auto Character::releaseAvatar() -> void {
        for (AvPart& p : avParts) {
            if (p.ebo) glDeleteBuffers(1, &p.ebo);
            if (p.vbo) glDeleteBuffers(1, &p.vbo);
            if (p.vao) glDeleteVertexArrays(1, &p.vao);
            if (p.tex && p.kind != AvatarPart::Face) glDeleteTextures(1, &p.tex);
        }
        avParts.clear();
        if (avFace[0]) glDeleteTextures(2 * FaceComposer::MOUTHS, avFace);
        for (GLuint& t : avFace) t = 0;
    }

auto Character::uploadAvatar() -> void {
        releaseAvatar();
        if (!avBase) return;
        const auto display=avatarOutfit(look,wearing);
        bool coveredHead=std::any_of(wearing.begin(),wearing.end(),[](const GearLook& g){return g.hidesHair();});
        const AvatarBase& B = *avBase;
        const float k = model.avatarK;
        hairFit.reset(avShape);
        if (!wearing.empty()) hairFit.includeGear(avShape,model);
        const float unit=avShape.faceUnit;
        glm::vec3 hairOrigin=avShape.mouthAnchor;
        if (!B.eyes.empty()) hairOrigin.y+=(B.eyes.front().y-B.mouth.y)*avShape.kHead;
        const int shownTop=(display.style.suit || display.style.outer==4)?0:display.avTop;
        shirtHem={};
        if (shownTop) {
            auto fabric=gClothing.get("top",shownTop);
            fabric.travel=std::min(fabric.travel,.026f);
            if (fabric.travel>0) for (float side:{-1.f,1.f})
                shirtHem.points.push_back({avShape.rest[AJ_PELVIS]+glm::vec3(side*.12f,.02f,0),AJ_PELVIS,fabric});
        }
        auto add = [&](const AvatarMesh& m, GLuint tex, std::vector<AvatarVertex> v, std::vector<uint32_t> idx,const AvatarPieces* generated=nullptr) {
            if (idx.empty()) return;
            AvPart p; p.kind=m.kind; p.tex=tex;
            if(fitView && m.kind==AvatarPart::Wear) {
                // Reuse the private upload texture and UVs. Red is cloth motion,
                // blue is spine, green is limbs. White shows blended weights.
                const uint8_t colours[]={45,133,255,255, 53,213,124,255, 245,71,49,255, 254,250,224,255};
                avTexture(tex,4,1,colours);
                for(auto& q:v) {
                    int k=int(std::max_element(q.weight,q.weight+4)-q.weight);
                    int joint=q.bone[k];
                    int band=joint>=AJ_COUNT?2:joint<=AJ_SPINE3?0:1;
                    if(q.weight[k]<180) band=3;
                    q.u=uint16_t((2*band+1)*8192);
                    q.v=32768;
                }
            }
            bool shirt=!generated && shownTop && m.name==avlook::TOPS[shownTop];
            // Visibility flags have already been consumed. Reuse the upload copy's
            // byte for hair only, leaving the file format and original meshes alone.
            for (size_t i=0;i<v.size();++i) {
                auto& q=v[i];
                bool strand=m.kind==AvatarPart::Hair;
                if (generated) strand=(i>=generated->fringeBegin && i<generated->fringeEnd) ||
                    (q.bone[0]>=AJ_COUNT && q.bone[0]<AJ_COUNT+lockSim.bones());
                // Decorative wings share the spine bone but are not the jacket.
                bool garment=!generated || i>=generated->garmentBegin || q.bone[0]!=AJ_SPINE3;
                if (!strand && garment && (m.kind==AvatarPart::Body || m.kind==AvatarPart::Wear))
                    hairFit.include(avShape,q);
                q.hide=0;
                if (strand || m.kind==AvatarPart::Cap) {
                    if (unit>.001f) {
                        glm::vec3 local=(glm::vec3(q.x,q.y,q.z)-hairOrigin)/unit;
                        float rise=display.style.hairRise(local);
                        q.y+=unit*rise;
                        q.z-=unit*rise*.32f;
                    }
                    if (strand) {
                        p.hairLow=std::min(p.hairLow,q.y); p.hairHigh=std::max(p.hairHigh,q.y);
                        q.hide=255;
                    }
                } else if (m.kind==AvatarPart::Wear) {
                    int joint=q.bone[0];
                    bool sleeve=joint==AJ_UARM_L || joint==AJ_LARM_L || joint==AJ_UARM_R || joint==AJ_LARM_R;
                    bool layered=generated && i>=generated->garmentBegin;
                    bool soft=display.style.suit || (display.style.outer && display.style.outer!=2);
                    if (sleeve && (shirt || (layered && display.style.arms!=2 && (soft || display.style.arms))))
                        q.hide=3;
                    else if (joint<=AJ_SPINE3) {
                        if (shirt) q.hide=1;
                        else if (layered && soft && q.y>avShape.rest[AJ_PELVIS].y+.09f) q.hide=2;
                        else if ((layered && display.style.lower) || (!generated && !shirt)) q.hide=4;
                    }
                }
            }
            glGenVertexArrays(1, &p.vao); glGenBuffers(1, &p.vbo); glGenBuffers(1, &p.ebo);
            glBindVertexArray(p.vao);
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(AvatarVertex)), v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
            const GLsizei st = sizeof(AvatarVertex);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (void*)offsetof(AvatarVertex, x));
            glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(AvatarVertex, nx));
            glVertexAttribPointer(2, 2, GL_UNSIGNED_SHORT, GL_TRUE, st, (void*)offsetof(AvatarVertex, u));
            glVertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, st, (void*)offsetof(AvatarVertex, bone));
            glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(AvatarVertex, weight));
            glVertexAttribPointer(5,1,GL_UNSIGNED_BYTE,GL_TRUE,st,(void*)offsetof(AvatarVertex,hide));
            for (int i = 0; i < 6; i++) glEnableVertexAttribArray(i);
            glBindVertexArray(0);
            p.count = (GLsizei)idx.size();
            avParts.push_back(p);
        };
        std::vector<uint8_t> px;
        const int shownBottom=(display.style.suit || display.style.lower>=3)?0:display.avBottom;
        // the body: painted; where a tight piece covers it, not drawn; in shoes, the feet tucked a little inside them
        if (const AvatarMesh* m = B.find(AvatarPart::Body, "")) {
            gAvatars.bodyTexture(B, display, px);
            GLuint t = avTexture(0, 256, 256, px.data());
            const uint8_t hideBit = (uint8_t)((display.style.suit || (display.style.lower==4 || display.style.lower==5) || shownBottom == 1 ? 1 : shownBottom == 2 ? 2 : 0) | avlook::TOP_HIDE[std::clamp(shownTop, 0, 3)]);
            bool boots=false, chest=false;
            for (const auto& g:wearing) {
                boots |= g.shape=="boots";
                chest |= g.shape=="cuirass" || g.shape=="mail" || g.shape=="jerkin";
            }
            auto underGear=[&](const AvatarVertex& q) {
                int b=q.bone[0];
                if (boots && (b==AJ_FOOT_L || b==AJ_FOOT_R || b==AJ_BALL_L || b==AJ_BALL_R ||
                    ((b==AJ_CALF_L || b==AJ_CALF_R) && q.y<glm::mix(B.rest[b+1].y,B.rest[b].y,.32f)))) return true;
                return chest && (b<=AJ_SPINE3 || b==AJ_CLAV_L || b==AJ_CLAV_R) &&
                       q.y>B.rest[AJ_PELVIS].y-.025f && q.y<B.rest[AJ_NECK].y-.018f;
            };
            const auto mask=display.style.suit ? GarmentFit{} : gClothing.get("outer",display.style.outer).fit;
            std::vector<uint32_t> idx, right;
            for (size_t i = 0; i + 2 < m->idx.size(); i += 3) {
                const AvatarVertex *a = &m->v[m->idx[i]], *b = &m->v[m->idx[i + 1]], *c = &m->v[m->idx[i + 2]];
                if(fitView!=1 && mask.covers(*a,B) && mask.covers(*b,B) && mask.covers(*c,B)) continue;
                if (!display.style.suit && (display.style.lower==9 || display.style.lower==10)) {
                    // Both greaves enclose the shins. The scout's boots include feet.
                    auto enclosed=[&](const AvatarVertex& q) {
                        int joint=q.bone[0];
                        if(joint==AJ_CALF_L || joint==AJ_CALF_R) return true;
                        if(display.style.lower==10 && (joint==AJ_FOOT_L || joint==AJ_FOOT_R ||
                           joint==AJ_BALL_L || joint==AJ_BALL_R)) return true;
                        return (joint==AJ_THIGH_L || joint==AJ_THIGH_R) && q.y<B.rest[AJ_PELVIS].y-.12f;
                    };
                    if(enclosed(*a) && enclosed(*b) && enclosed(*c)) continue;
                }
                if ((boots || chest) && underGear(*a) && underGear(*b) && underGear(*c)) continue;
                // The suit covers the torso and legs continuously. Keep the neck,
                // hands and feet visible past the three garment openings.
                if (display.style.suit || display.style.lower==5) {
                    auto covered=[&](const AvatarVertex& q) {
                        int bone=q.bone[0];
                        if (!display.style.suit) {
                            if (bone==AJ_PELVIS) return q.y<B.rest[AJ_PELVIS].y;
                            if (bone==AJ_THIGH_L || bone==AJ_THIGH_R) return true;
                            if (bone!=AJ_CALF_L && bone!=AJ_CALF_R) return false;
                        }
                        if (bone==AJ_HEAD || bone==AJ_NECK || bone==AJ_HAND_L || bone==AJ_HAND_R ||
                            bone==AJ_FOOT_L || bone==AJ_FOOT_R || bone==AJ_BALL_L || bone==AJ_BALL_R) return false;
                        if (bone==AJ_LARM_L || bone==AJ_LARM_R || bone==AJ_CALF_L || bone==AJ_CALF_R) {
                            auto axis=B.rest[bone+1]-B.rest[bone];
                            return glm::dot(glm::vec3(q.x,q.y,q.z)-B.rest[bone],axis)<.84f*glm::dot(axis,axis);
                        }
                        // Hide the shoulder shelf under the raised shirt collar.
                        return q.y<B.rest[AJ_NECK].y+.018f;
                    };
                    if (covered(*a) && covered(*b) && covered(*c)) continue;
                }
                // Keep an underlap behind the moving hem and exposed waistband.
                bool underHem=shownTop && std::min({a->y,b->y,c->y})<B.rest[AJ_PELVIS].y+.16f;
                if (!underHem && (a->hide & hideBit) && (b->hide & hideBit) && (c->hide & hideBit)) continue;
                // Select by rest position, independent of the UV islands or the pose.
                auto& side = display.style.rightLeg && a->x+b->x+c->x < 0 ? right : idx;
                side.insert(side.end(), { m->idx[i], m->idx[i + 1], m->idx[i + 2] });
            }
            std::vector<AvatarVertex> v = shaped(*m);
            if (!display.style.suit && display.style.lower==4) {
                // Tuck the covered thigh into the shorts. Fade out before
                // the cuff so the visible knee keeps its original width.
                for (auto& p:v) {
                    int leg=p.bone[0];
                    if (leg!=AJ_THIGH_L && leg!=AJ_THIGH_R) continue;
                    auto start=avShape.rest[leg];
                    auto axis=avShape.rest[leg+1]-start;
                    glm::vec3 pos(p.x,p.y,p.z);
                    float t=glm::dot(pos-start,axis)/glm::dot(axis,axis);
                    float tuck=.28f*glm::smoothstep(-.1f,.16f,t)*(1-glm::smoothstep(.51f,.73f,t));
                    auto offset=(start+axis*t-pos)*tuck;
                    p.x+=offset.x; p.y+=offset.y; p.z+=offset.z;
                }
            }
            if (display.avShoes > 0 && (display.style.suit || display.style.lower!=10)) {
                static const float TOP[5] = { 0, 0.10f, 0.25f, 0.10f, 0.14f };   // (the builder's: how far up the shoe comes)
                const float top = TOP[display.avShoes] * B.shoeK;
                std::map<int, glm::vec3> bins;   // (side, 1 cm of height) → x, z sums and a count
                auto key = [&](const AvatarVertex& q) { return (q.x > 0 ? 1000 : 0) + (int)std::floor(q.y / 0.01f); };
                for (const AvatarVertex& q : v) if (q.y <= top) { glm::vec3& s = bins[key(q)]; s += glm::vec3(q.x, q.z, 1.0f); }
                for (AvatarVertex& q : v) if (q.y <= top) {
                    glm::vec3 s = bins[key(q)]; float cx = s.x / s.z, cz = s.y / s.z;
                    float f = q.y < 0.09f ? 0.86f : 0.86f + 0.08f * std::min(1.0f, (q.y - 0.09f) / 0.06f);
                    q.x = cx + (q.x - cx) * f; q.z = cz + (q.z - cz) * f;
                }
            }
            if (!right.empty()) {
                Appearance other=display;
                other.avLegs=display.style.rightLeg-1;
                other.legColor=display.style.rightLegColour;
                gAvatars.bodyTexture(B,other,px);
                add(*m,avTexture(0,256,256,px.data()),v,std::move(right));
            }
            add(*m, t, std::move(v), std::move(idx));
        }
        if (const AvatarMesh* m = B.find(AvatarPart::Face, "")) {
            for (int f = 0; f < 2 * FaceComposer::MOUTHS; f++) {
                gAvatars.faceTexture(B, display, f / FaceComposer::MOUTHS == 1, f % FaceComposer::MOUTHS, px);
                cachedMotion[f]=glm::ivec3(0);
                cachedReaction[f]=0;
                avFace[f] = avTexture(0, AvatarLibrary::FR, AvatarLibrary::FR, px.data());
            }
            add(*m, avFace[0], shaped(*m), m->idx);
        }
        auto withTex = [&](const AvatarMesh* m, const AvatarImage& im) {
            if (!m || !im.ok()) return;
            add(*m, avTexture(0, im.w, im.h, im.px.data()), shaped(*m), m->idx);
        };

        AvatarImage im;
        const AvatarMesh* cap = B.find(AvatarPart::Cap, "");
        if (cap && !coveredHead) { gAvatars.hairTexture(B, cap->name, display.hair, im); withTex(cap, im); }
        hairSim.clear(); hairSph.clear();
        groomFringe=accessoryFringe=false;
        fringeSim.clear();
        auto bindBangs=[&](AvatarPieces& style,int slot) {
            if (!style.bindFringe(slot)) return false;
            glm::vec3 top=style.fringeOrigin+style.fringeScale*glm::vec3(0,.39f,.04f);
            fringeSim.setup({{top,top+style.fringeScale*glm::vec3(0,-.30f,.04f)}});
            fringeSim.gravity=1.5f; fringeSim.stiffTip=.12f;
            fringeSim.maxBend=.15f; fringeSim.damping=.77f;
            return true;
        };
        hairSim.gravity=9.8f; hairSim.maxBend=0.70f;
        if (!coveredHead && (display.style.cut==0 || display.style.cut==4) && !gAvatars.hairIds.empty()) {
            const std::string& h = gAvatars.hairIds[(size_t)std::clamp(display.avHair, 0, (int)gAvatars.hairIds.size() - 1)];
            auto profile=gHairProfiles.styles.find(h);
            if (display.style.cut==0 && profile!=gHairProfiles.styles.end()) {
                AvatarPieces groom(B,avShape,display,&profile->second);
                hairSim.setup(groom.locks);
                groomFringe=bindBangs(groom,AJ_COUNT+hairSim.bones());
                hairSim.gravity=2.6f; hairSim.maxBend=0.30f;
                const auto& palette=groom.palette;
                add(groom.mesh,avTexture(0,palette.w,1,palette.px.data()),std::move(groom.mesh.v),std::move(groom.mesh.idx));
            } else if (const AvatarMesh* m = B.find(AvatarPart::Hair, h)) {
                gAvatars.hairTexture(B, h, display.hair, im);
                auto rig = B.hairRigs.find(h);
                if (im.ok()) {
                    auto v = shaped(*m);
                    if (rig != B.hairRigs.end()) {   // hair that swings: its points on the hair's bones (after the 23 joints), its chains shaped too
                        for (size_t i = 0; i < v.size(); i++)
                            for (int j = 0; j < 4; j++) {
                                uint8_t b = rig->second.pts[i][(size_t)j];
                                v[i].bone[j] = (uint8_t)(b == 0 ? AJ_HEAD : AJ_COUNT + b - 1); v[i].weight[j] = rig->second.pts[i][(size_t)j + 4];
                            }
                        const uint8_t hb[4] = { (uint8_t)AJ_HEAD, 0, 0, 0 }, hw[4] = { 255, 0, 0, 0 };
                        std::vector<std::vector<glm::vec3>> chains = rig->second.chains;
                        for (auto& c : chains) for (glm::vec3& p : c) p = avatarMove(B, avShape, p, hb, hw);
                        hairSim.setup(chains, rig->second.links);
                        for (const HairSphere& s : B.hairSpheres) {
                            const uint8_t sb[4] = { (uint8_t)s.joint, 0, 0, 0 };
                            hairSph.push_back({ s.joint, avatarMove(B, avShape, s.c, sb, hw), s.r });
                        }
                    }
                    // Classify in the bind pose, so the colour follows the original hair bones.
                    const auto& style=display.style;
                    auto paint=[&](glm::u8vec3 colour,std::vector<uint32_t> ids) {
                        if (ids.empty()) return;
                        gAvatars.hairTexture(B,h,colour,im);
                        if (style.shine || style.tintOn[2]) {
                            auto& keys=B.hairKeys.at(h).px;
                            for (size_t i=0;i<keys.size();i+=4) if (keys[i]==2)
                                for (int c=0;c<3;c++) im.px[i+c]=(style.tintOn[2]?style.tintRGB[2]:style.second)[c];
                        }
                        add(*m,avTexture(0,im.w,im.h,im.px.data()),v,std::move(ids));
                    };
                    if (!style.dye) paint(display.hair,m->idx);
                    else {
                        std::vector<uint32_t> primary,accent;
                        float low=B.height, high=0;
                        for (auto& q:m->v) { low=std::min(low,q.y); high=std::max(high,q.y); }
                        for (size_t i=0;i+2<m->idx.size();i+=3) {
                            glm::vec3 p(0);
                            for (int k=0;k<3;k++) {
                                auto& q=m->v[m->idx[i+k]];
                                p+=glm::vec3(q.x,q.y,q.z)/3.0f;
                            }
                            float height=(p.y-low)/std::max(0.001f,high-low);
                            bool dyed=style.dye==1 ? p.x>0 : style.dye==2 ? height<0.32f :
                                      style.dye==3 ? height>0.78f : style.dye==4 ? p.z>B.rest[AJ_HEAD].z+0.045f :
                                      (int)std::floor(std::abs(p.x)*55)%3==1;
                            auto& idx=dyed?accent:primary;
                            idx.insert(idx.end(),m->idx.begin()+i,m->idx.begin()+i+3);
                        }
                        paint(display.hair,std::move(primary)); paint(style.accent,std::move(accent));
                    }
                }
            }
        }
        if (display.avShoes > 0 && (display.style.suit || display.style.lower!=10)) {
            const char* n = avlook::SHOES[display.avShoes];
            auto it = gAvatars.shoes.find(n);
            if (it != gAvatars.shoes.end()) withTex(B.find(AvatarPart::Shoes, n), it->second);
        }
        // a top: drawn over the rest; the shorts or skirt under it lose what it covers (their waistband stays inside)
        const uint8_t topBit = avlook::TOP_HIDE[std::clamp(shownTop, 0, 3)];
        if (shownBottom > 0) {
            const char* n = avlook::BOTTOMS[display.avBottom]; gAvatars.wearTexture(n, display.avBottomCol, im, (display.style.fabric & 2) ? &display.style : nullptr);
            if (const AvatarMesh* m = B.find(AvatarPart::Wear, n); m && im.ok()) {
                std::vector<uint32_t> idx;
                for (size_t i = 0; i + 2 < m->idx.size(); i += 3) {
                    if (topBit && (m->v[m->idx[i]].hide & topBit) && (m->v[m->idx[i + 1]].hide & topBit) && (m->v[m->idx[i + 2]].hide & topBit)) continue;
                    idx.insert(idx.end(), { m->idx[i], m->idx[i + 1], m->idx[i + 2] });
                }
                add(*m, avTexture(0, im.w, im.h, im.px.data()), shaped(*m), std::move(idx));
            }
        }
        if (shownTop > 0) { const char* n = avlook::TOPS[display.avTop]; gAvatars.wearTexture(n, display.avTopCol, im, (display.style.fabric & 1) ? &display.style : nullptr); withTex(B.find(AvatarPart::Wear, n), im); }
        if (!display.style.suit && display.style.lower!=5 && display.avWarmers > 0) { gAvatars.wearTexture("Legwarmers", display.avWarmersCol, im); withTex(B.find(AvatarPart::Wear, "Legwarmers"), im); }
        AvatarPieces pieces(B,avShape,display);
        lockSim.setup(pieces.locks);
        lockSim.gravity=1.5f;
        lockSim.maxBend=0.22f;
        mantleSim.setup(pieces.tails,{{0,1}});
        cloth=std::move(pieces.cloth);
        // Imported garments share the accessory matrix palette. Keep their
        // draws after all library hair, which reuses the same extra slots.
        wardrobe::selected(display.style,coveredHead,[&](const char* key) {
            auto* part=wardrobe::get(key,B.id);
            if(!part) return;
            auto vertices=shaped(part->mesh);
            wardrobe::fitPanels(key,vertices,B,avShape,display);
            wardrobe::drape(key,vertices,avShape,display.style,cloth,AJ_COUNT+lockSim.bones()+mantleSim.bones());
            auto& img=part->image;
            add(part->mesh,avTexture(0,img.w,img.h,img.px.data()),std::move(vertices),part->mesh.idx);
            avParts.back().accessory=true;
        });
        auto mantle=gClothing.get("back",3);
        mantleDrag=mantle.drag;
        accessoryFringe=bindBangs(pieces,AJ_COUNT+lockSim.bones()+mantleSim.bones()+(int)cloth.points.size());
        mantleSim.gravity=mantle.gravity;
        mantleSim.damping=mantle.damping;
        mantleSim.stiffTip=mantle.spring;
        mantleSim.maxBend=mantle.travel*4.f;
        if (!pieces.mesh.idx.empty()) {
            const auto& pal=pieces.palette;
            add(pieces.mesh,avTexture(0,pal.w,pal.h,pal.px.data()),std::move(pieces.mesh.v),std::move(pieces.mesh.idx),&pieces);
            avParts.back().accessory=true;
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        (void)k;
    }

auto Character::upload() -> void {
        uploadAvatar();
        std::vector<PartVertex> all;
        for (int b = 0; b < BONE_COUNT; b++) {
            first[b] = (GLint)all.size();
            count[b] = (GLsizei)model.parts[b].size();
            all.insert(all.end(), model.parts[b].begin(), model.parts[b].end());
        }
        uploadPartMesh(all, vao, vbo);

        // the painted face, open and blinking, each with its mouth shapes
        std::vector<uint8_t> px;
        for (int k = 0; k < 2 * FaceComposer::MOUTHS; k++) {
            gFaces.compose(look, k / FaceComposer::MOUTHS == 1, px, k % FaceComposer::MOUTHS);
            if (!faceTex[k]) glGenTextures(1, &faceTex[k]);
            glBindTexture(GL_TEXTURE_2D, faceTex[k]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);   // soft low-res paint
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, FaceComposer::R, FaceComposer::R, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }

auto Character::release() -> void {
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (heldVbo) glDeleteBuffers(1, &heldVbo);
        if (heldVao) glDeleteVertexArrays(1, &heldVao);
        if (offVbo) glDeleteBuffers(1, &offVbo);
        if (offVao) glDeleteVertexArrays(1, &offVao);
        if (faceTex[0]) glDeleteTextures(2 * FaceComposer::MOUTHS, faceTex);
        releaseAvatar();
        vao = vbo = heldVao = heldVbo = offVao = offVbo = 0;
        heldCount = offCount = 0; heldKind.clear(); offKind.clear();
        for (GLuint& t : faceTex) t = 0;
    }

auto CharacterRenderer::init() -> bool {
        body = link(R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
uniform mat4 uViewProj; uniform mat4 uModel; uniform vec3 uCamPos; uniform vec4 uClip;
// the whole body in one draw: its bones' matrices, and where each
// bone's vertices start (they're one after another, in bone order)
uniform int uSkinned; uniform mat4 uBones[15]; uniform int uFirst[15];
out vec3 vColor; out vec3 vNormal; out float vDist;
mat4 modelOf() {
    if (uSkinned == 0) return uModel;
    int b = 0;
    for (int i = 1; i < 15; i++) if (gl_VertexID >= uFirst[i]) b = i;
    return uBones[b];
}
void main() {
    mat4 M = modelOf();
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    vNormal = mat3(M) * aNormal;
    vColor = aColor; vDist = length(world.xyz - uCamPos);
    gl_Position = uViewProj * world;
})", R"(#version 460 core
in vec3 vColor; in vec3 vNormal; in float vDist;
uniform vec3 uFogColor; uniform float uFogDensity;
uniform vec3 uLightDir;     // toward the sun or moon
uniform vec3 uSkyTint;      // sky light reaching the character (baked light × sun/moon)
uniform float uHitWhite;
uniform vec3 uBlockTint;    // glowing blocks' light reaching it
out vec4 outColor;
void main() {
    // toon: a soft sky/ground fill plus the sun or moon in three
    // hard steps, gentle for a muted look; nearby lamps add their colour
    vec3 n = normalize(vNormal);
    float d = max(dot(n, uLightDir), 0.0);
    float ramp = d < 0.25 ? 0.49 : (d < 0.5 ? 0.76 : 1.0);
    vec3 fill = mix(vec3(0.80, 0.75, 0.93), vec3(1.0), n.y * 0.5 + 0.5);
    vec3 c = vColor * (uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint);
    c = mix(c, vec3(1.0), uHitWhite);
    float fog = 1.0 - exp(-vDist * uFogDensity);
    outColor = vec4(mix(c, uFogColor, fog), 1.0);
})");
        face = link(R"(#version 460 core
layout(location = 0) in vec2 aCorner;       // -0.5 .. 0.5
uniform mat4 uViewProj; uniform mat4 uModel; uniform vec3 uCenter; uniform float uSize; uniform vec4 uClip;
out vec2 vUv;
void main() {
    vUv = vec2(aCorner.x + 0.5, 0.5 - aCorner.y);
    vec4 world = uModel * vec4(uCenter + vec3(aCorner * uSize, 0.0), 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    gl_Position = uViewProj * world;
})", R"(#version 460 core
in vec2 vUv; uniform sampler2D uFace; uniform vec3 uTint; uniform float uHitWhite;
out vec4 outColor;
void main() {
    vec4 c = texture(uFace, vUv);
    if (c.a < 0.35) discard;
    outColor = vec4(mix(c.rgb * uTint, vec3(1.0), uHitWhite), 1.0);
})");
        normals = link(R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in float aPart;
uniform mat4 uViewProj; uniform mat4 uModel; uniform mat4 uView; uniform vec4 uClip;
uniform int uSkinned; uniform mat4 uBones[15]; uniform int uFirst[15];   // (as the body pass)
out vec3 vN; out vec3 vColor; flat out float vPart;
mat4 modelOf() {
    if (uSkinned == 0) return uModel;
    int b = 0;
    for (int i = 1; i < 15; i++) if (gl_VertexID >= uFirst[i]) b = i;
    return uBones[b];
}
void main() {
    mat4 M = modelOf();
    vN = mat3(uView) * (mat3(M) * aNormal);
    vColor = aColor; vPart = aPart;
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    gl_Position = uViewProj * world;
})", R"(#version 460 core
in vec3 vN; in vec3 vColor; flat in float vPart;
uniform vec4 uGlow;                        // the character's outline glow (rgb, a = strength)
layout(location = 0) out vec4 outNormal;
layout(location = 1) out vec4 outAlbedo;   // a = which part (body, hair, hat …)
layout(location = 2) out vec4 outGlow;
void main() { outNormal = vec4(normalize(vN) * 0.5 + 0.5, 1.0); outAlbedo = vec4(vColor, vPart / 255.0); outGlow = uGlow; }
)");
        // ── Monsters (character/MonsterModel.h): a mesh skinned to its own
        // skeleton, up to 4 bones a vertex; the same toon bands, and into
        // the same edge buffer as the characters
        static const char* MON_VS = R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in uvec4 aBone;
layout(location = 4) in vec4 aWeight;
layout(location = 5) in uint aTag;   // 0 the body, 1 an eye, 2 the rune's canvas (tools/import_monster.py --runes), 3 its own colours shine in the dark (tools/serpent_shapes.py)
uniform mat4 uViewProj; uniform mat4 uView; uniform vec3 uCamPos; uniform vec4 uClip;
uniform mat4 uSkin[64];          // per bone: rest → posed, in the world
out vec3 vColor; out vec3 vNormal; out vec3 vViewN; out float vDist; flat out uint vTag;
out vec3 vRest;                  // where it is at rest (model units): the rune's paint is laid on by it
void main() {
    mat4 M = uSkin[aBone.x] * aWeight.x + uSkin[aBone.y] * aWeight.y + uSkin[aBone.z] * aWeight.z + uSkin[aBone.w] * aWeight.w;
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    vNormal = mat3(M) * aNormal;
    vViewN = mat3(uView) * vNormal;
    vColor = aColor; vDist = length(world.xyz - uCamPos); vTag = aTag; vRest = aPos;
    gl_Position = uViewProj * world;
})";
        monBody = link(MON_VS, R"(#version 460 core
in vec3 vColor; in vec3 vNormal; in vec3 vViewN; in float vDist; flat in uint vTag; in vec3 vRest;
uniform vec3 uFogColor; uniform float uFogDensity;
uniform vec3 uLightDir; uniform vec3 uSkyTint; uniform vec3 uBlockTint;
uniform vec4 uFlash;             // rgb, a = how much (a hit's flash)
uniform int  uRune;              // 1: it has a rune, painted on its canvas (0: none)
uniform vec4 uRuneColor;         // its colour; a = how lit the eyes are (0..1, as it casts)
uniform int  uRuneGlow;          // Settings > Rune glow: 0 plain (painted on, lit like the body), 1 glowing
uniform vec3 uRuneAt, uRuneR, uRuneU;   // the glyph's middle at rest, its right and up (unit), model units
uniform float uRuneCell;         // one of its 7 x 7 cells
uniform int  uRuneRows[7];       // the glyph: a row each, top (toward uRuneU) first, bit i = column i from the left
out vec4 outColor;
void main() {
    // the rune, painted on the canvas: which glyph cell this pixel is in, at rest
    bool rune = false;
    if (vTag == 2u && uRune == 1) {
        vec3 p = vRest - uRuneAt;
        float cx = dot(p, uRuneR) / uRuneCell + 3.5, cy = 3.5 - dot(p, uRuneU) / uRuneCell;
        if (cx >= 0.0 && cx < 7.0 && cy >= 0.0 && cy < 7.0) rune = ((uRuneRows[int(cy)] >> int(cx)) & 1) != 0;
    }
    // (the characters' toon light: three hard steps of the sun or moon over a soft fill)
    vec3 n = normalize(vNormal);
    float d = max(dot(n, uLightDir), 0.0);
    float ramp = d < 0.25 ? 0.49 : (d < 0.5 ? 0.76 : 1.0);
    vec3 fill = mix(vec3(0.80, 0.75, 0.93), vec3(1.0), n.y * 0.5 + 0.5);
    vec3 c = vColor * (uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint);
    if (rune) {
        // the rune: its own light, brighter as it casts (plain: paint, lit like the rest)
        vec3 lit = uRuneColor.rgb * (uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint);
        c = uRuneGlow == 1 ? uRuneColor.rgb * (0.8 + 0.6 * uRuneColor.a) : lit;
    } else if (vTag == 1u && uRuneGlow == 1 && uRuneColor.a > 0.0) {
        vec3 lit = uRuneColor.rgb / max(max(uRuneColor.r, uRuneColor.g), max(uRuneColor.b, 1e-3));   // (its hue at full brightness)
        c = mix(c, lit, uRuneColor.a);                                                                // the eyes lit
    } else if (vTag == 3u && uRuneGlow == 1 && uRuneColor.a > 0.0) c = max(c, vColor * 0.8 * uRuneColor.a);
    c = mix(c, uFlash.rgb, uFlash.a);
    float fog = 1.0 - exp(-vDist * uFogDensity);
    outColor = vec4(mix(c, uFogColor, fog), 1.0);
})");
        monNormals = link(MON_VS, R"(#version 460 core
in vec3 vColor; in vec3 vNormal; in vec3 vViewN; in float vDist;
uniform vec4 uGlow;
layout(location = 0) out vec4 outNormal;
layout(location = 1) out vec4 outAlbedo;
layout(location = 2) out vec4 outGlow;
void main() {
    outNormal = vec4(normalize(vViewN) * 0.5 + 0.5, 1.0); outAlbedo = vec4(vColor, 0.0); outGlow = uGlow; }
)");
        // an avatar (character/Avatar.h): its meshes skinned to its 23 bones, textured, with the same light bands
        static const char* AV_VS = R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aBone;
layout(location = 4) in vec4 aWeight;
uniform mat4 uViewProj; uniform mat4 uView; uniform vec3 uCamPos; uniform vec4 uClip;
layout(location=5) in float aStrand;
uniform mat4 uChestLocal;
uniform vec2 uHairHeight;
uniform vec4 uHairPlanes[20];
uniform vec4 uBend; // arm lift L/R and elbow flex L/R
uniform vec4 uTorso; // pelvis height, neck height, forward bend, outer ease
uniform vec3 uHem[2];
uniform vec3 uElbows[2];
uniform vec2 uBand;
out vec2 vDye;
uniform vec2 uHairCenters[10];
uniform vec4 uArmAxis[4];
float support(vec4 v) { return max(max(v.x,v.y),max(v.z,v.w)); }
vec3 clearGarment(vec3 p) {
    // Resolve strand edges too, not just the sparse chain centreline.
    for (int i=0;i<4;i+=2) {
        vec3 axis=uArmAxis[i+1].xyz-uArmAxis[i].xyz;
        vec3 d=p-uArmAxis[i].xyz;
        vec3 delta=d-axis*clamp(dot(d,axis)/max(dot(axis,axis),1e-7),0.,1.);
        float dist=length(delta);
        if (dist<uArmAxis[i].w)
            p+=(dist>1e-5 ? delta/dist : vec3(0,0,-1))*(uArmAxis[i].w-dist);
    }
    float row=9.*(p.y-uHairHeight.x)/max(.01,uHairHeight.y-uHairHeight.x);
    float fade=smoothstep(-1.,0.,row)*(1.-smoothstep(8.55,9.8,row));
    if (fade<=0.) return p;
    row=clamp(row,0.,9.);
    int k=2*min(8,int(row));
    float t=row-float(k/2);
    vec4 a=mix(uHairPlanes[k],uHairPlanes[k+2],t);
    vec4 b=mix(uHairPlanes[k+1],uHairPlanes[k+3],t);
    vec2 center=mix(uHairCenters[k/2],uHairCenters[k/2+1],t);
    vec2 d=p.xz-center;
    if (dot(d,d)<1e-8) d=vec2(0,-.001);
    float m=support(vec4(d.x,-d.x,d.y,-d.y)/a);
    m=max(m,support(vec4(d.x+d.y,-d.x-d.y,d.x-d.y,d.y-d.x)*.70710678/b));
    // Ease into contact over the last few millimetres outside the shell.
    float gap=max(.08-abs(1.-m),0.);
    float push=max(1.-m,0.)+gap*gap/.32;
    if (push>0.) {
        vec2 correction=d*(push/max(.0001,m));
        // Keep locks behind the pack travelling backwards instead of
        // spreading sideways when an animated point is deep in the shell.
        float rear=smoothstep(.14,.22,a.w)*smoothstep(.25,.70,-d.y/max(.001,length(d)));
        // Use the nearer bevel at this X. Projecting every point to the
        // deepest plane makes a strand snap at the diagonal boundary.
        float depth=min(a.w,min(1.41421356*b.y+d.x,1.41421356*b.z-d.x));
        float edge=max(d.x/a.x,-d.x/a.y);
        rear*=1.-smoothstep(.74,1.,edge);
        vec2 back=vec2(0.,min(0.,-depth-d.y));
        p.xz+=fade*mix(correction,back,rear);
    }
    return p;
}
uniform mat4 uSkin[64];          // per bone: rest (metres) → posed, in the world (the 23 joints, then the hair's: AV_SKIN)
out vec3 vNormal; out vec3 vViewN; out vec2 vUv; out float vDist;
void main() {
    mat4 M = uSkin[aBone.x] * aWeight.x + uSkin[aBone.y] * aWeight.y + uSkin[aBone.z] * aWeight.z + uSkin[aBone.w] * aWeight.w;
    vec4 world = M * vec4(aPos, 1.0);
    int layer=int(aStrand*255.+.5);
    float side=smoothstep(-.13,.13,aPos.x);
    float lift=mix(uBend.y,uBend.x,side);
    float level=(aPos.y-uTorso.x)/max(.1,uTorso.y-uTorso.x);
    vec3 radial=vec3(aPos.x,0,aPos.z);
    radial/=max(length(radial),.02);
    vDye=vec2(0);
    if (layer==1 || layer==2) {
        float lower=1.-smoothstep(.06,.86,level);
        float pull=lift*lower*(layer==1?.038:.024);
        vec3 offset=vec3(0,pull,0)+radial*(pull*.22+uTorso.z*.009*lower);
        if (layer==1) {
            vec3 sway=mix(uHem[0],uHem[1],side);
            offset+=radial*max(0.,dot(sway,radial))*lower;
            offset.y+=sway.y*lower*.38;
        } else offset+=radial*uTorso.w*lower;
        world.xyz+=mat3(M)*offset;
    } else if (layer==3) {
        int i=aPos.x>0.?0:1;
        vec3 d=aPos-uElbows[i];
        float crease=1.-smoothstep(.035,.14,length(d));
        float flex=i==0?uBend.z:uBend.w;
        vec3 puff=d/max(.03,length(d));
        puff.y=-d.y*2.;
        world.xyz+=mat3(M)*puff*(.013*flex*crease);
    } else if (layer==4) {
        float band=1.-smoothstep(.02,.2,abs(level-.12));
        world.xyz+=mat3(M)*(radial*.008+vec3(0,.013,0))*band*uTorso.z;
    }
    if (aStrand>.5) {
        float f=clamp((aPos.y-uBand.x)/max(.01,uBand.y-uBand.x),0.,1.);
        vDye=vec2(smoothstep(.68,.92,f),1.-smoothstep(.08,.34,f));
        vec3 p=(uChestLocal*world).xyz;
        world.xyz+=mat3(uSkin[4])*(clearGarment(p)-p);
    }
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    vNormal = mat3(M) * aNormal;
    vViewN = mat3(uView) * vNormal;
    vUv = aUv; vDist = length(world.xyz - uCamPos);
    gl_Position = uViewProj * world;
})";
        avBody = link(AV_VS, R"(#version 460 core
in vec3 vNormal; in vec3 vViewN; in vec2 vUv; in float vDist;
uniform sampler2D uTex;
in vec2 vDye;
uniform vec4 uRoots, uTips;
uniform int uPainted;
uniform float uHitWhite;
uniform int uBaked;              // 1: the hair, its light already painted in (lit only by the sky and lamps)
uniform vec3 uFogColor; uniform float uFogDensity;
uniform vec3 uLightDir; uniform vec3 uSkyTint; uniform vec3 uBlockTint;
out vec4 outColor;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    vec3 n = normalize(vNormal); if (!gl_FrontFacing) n = -n;
    float d = max(dot(n, uLightDir), 0.0);
    float ramp = d < 0.25 ? 0.49 : (d < 0.5 ? 0.76 : 1.0);
    vec3 fill = mix(vec3(0.80, 0.75, 0.93), vec3(1.0), n.y * 0.5 + 0.5);
    vec3 light = uBaked == 1 ? uSkyTint * 0.95 + uBlockTint : uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint;
    // A warm midtone and cool occlusion. The face gets a lighter shadow
    // so pixel lashes and pupils stay distinct in grazing light.
    if (uPainted != 0 && uBaked == 0) {
        vec3 band = d < 0.16 ? vec3(0.63,0.54,0.72) :
                    d < 0.54 ? vec3(0.91,0.79,0.84) : vec3(1.06,1.01,0.98);
        if (uPainted == 2) band = mix(band,vec3(1.04,1.0,0.98),0.56);
        light = band * uSkyTint + uBlockTint;
    }
    float value=clamp(dot(t.rgb,vec3(.3,.59,.11))+.62,.64,1.1);
    t.rgb=mix(t.rgb,uRoots.rgb*value,vDye.x*uRoots.w);
    t.rgb=mix(t.rgb,uTips.rgb*value,vDye.y*uTips.w);
    vec3 c = mix(t.rgb * light, vec3(1.0), uHitWhite);
    float fog = 1.0 - exp(-vDist * uFogDensity);
    outColor = vec4(mix(c, uFogColor, fog), 1.0);
})");
        avNormals = link(AV_VS, R"(#version 460 core
in vec3 vNormal; in vec3 vViewN; in vec2 vUv; in float vDist;
uniform sampler2D uTex; uniform vec4 uGlow; uniform float uPart;
layout(location = 0) out vec4 outNormal;
layout(location = 1) out vec4 outAlbedo;
layout(location = 2) out vec4 outGlow;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    vec3 n = normalize(vViewN); if (!gl_FrontFacing) n = -n;
    outNormal = vec4(n * 0.5 + 0.5, 1.0); outAlbedo = vec4(t.rgb, uPart / 255.0); outGlow = uGlow; }
)");
        edges = link(R"(#version 460 core
const vec2 P[3] = vec2[3](vec2(-1,-1), vec2(3,-1), vec2(-1,3));
void main() { gl_Position = vec4(P[gl_VertexID], 0.0, 1.0); }
)", R"(#version 460 core
uniform sampler2D tNormal, tAlbedo, tDepth, tGlow;
uniform vec2 uInvSize; uniform int uMode, uColor; uniform float uThick;
out vec4 outColor;
float sil(vec2 uv) { return texture(tNormal, uv).a; }
void main() {
    vec2 uv = gl_FragCoord.xy * uInvSize;
    vec4 n0 = texture(tNormal, uv);
    float d0 = texture(tDepth, uv).r;
    float edge = 0.0, depth = n0.a > 0.5 ? d0 : 1.0;
    vec4 a0 = texture(tAlbedo, uv);
    vec3 under = a0.rgb;
    vec4 glow = n0.a > 0.5 ? texture(tGlow, uv) : vec4(0.0);   // the glow of the figure this line belongs to
    vec2 o[4] = vec2[4](vec2(1,0), vec2(-1,0), vec2(0,1), vec2(0,-1));
    for (int i = 0; i < 4; i++) {
        vec2 q = uv + o[i] * uInvSize * uThick;
        vec4 n = texture(tNormal, q);
        float d = texture(tDepth, q).r;
        if (n0.a > 0.5 && n.a > 0.5) {
            // depth jump (compare in a roughly linear form) or a sharp crease
            float l0 = 1.0 / (1.0 - d0 + 1e-6), l1 = 1.0 / (1.0 - d + 1e-6);
            float de = abs(l1 - l0) / max(l0, 1e-6);
            float ne = 1.0 - dot(normalize(n0.rgb * 2.0 - 1.0), normalize(n.rgb * 2.0 - 1.0));
            edge = max(edge, max(step(0.045, de), step(0.55, ne)));
            // where hair meets a hat (or the body), always a line
            if (abs(texture(tAlbedo, q).a - a0.a) > 0.002) { edge = 1.0; depth = min(depth, d); }
        } else if (n0.a > 0.5 || n.a > 0.5) {
            edge = 1.0;                                     // silhouette, both sides
            if (n.a > 0.5) {
                depth = min(depth, d); under = texture(tAlbedo, q).rgb;
                vec4 g = texture(tGlow, q);
                if (g.a > glow.a) glow = g;
            }
        }
    }
    vec3 ink = vec3(0.05, 0.04, 0.06);
    vec4 c = vec4(0.0);
    if (edge > 0.5 && (uMode >= 1 || glow.a > 0.02)) {
        vec3 line = uColor == 1 ? mix(under * 0.35, ink, 0.55) : ink;
        // a glowing figure's lines take its colour (they stay ink
        // when lines are off and only the glow shows)
        c = vec4(mix(line, glow.rgb, glow.a), uMode >= 1 ? 1.0 : glow.a);
    }
    if (uMode == 2 && c.a == 0.0 && n0.a < 0.5) {
        // colour echo behind the figure, like a print misregistration;
        // a glowing figure echoes in two tones of its glow
        vec2 qa = uv + vec2(-7.0, 5.0) * uInvSize, qb = uv + vec2(7.0, -3.0) * uInvSize;
        if (sil(qa) > 0.5) {
            vec4 g = texture(tGlow, qa);
            c = vec4(mix(vec3(0.84, 0.64, 0.74), g.rgb, g.a), 0.6 + 0.3 * g.a); depth = texture(tDepth, qa).r;
        } else if (sil(qb) > 0.5) {
            vec4 g = texture(tGlow, qb);
            c = vec4(mix(vec3(0.62, 0.72, 0.84), g.rgb * 0.55, g.a), 0.6 + 0.3 * g.a); depth = texture(tDepth, qb).r;
        }
    }
    if (c.a == 0.0 && n0.a < 0.5) {
        // the halo: a glowing figure within a few pixels
        float best = 0.0; vec3 hc = vec3(0.0); float hd = 1.0;
        for (int r = 1; r <= 2; r++) {
            float rad = uThick * (r == 1 ? 2.5 : 4.5), fall = r == 1 ? 0.7 : 0.35;
            for (int i = 0; i < 8; i++) {
                float an = 0.7854 * float(i) + 0.39 * float(r);
                vec2 q = uv + vec2(cos(an), sin(an)) * rad * uInvSize;
                if (sil(q) < 0.5) continue;
                vec4 g = texture(tGlow, q);
                if (g.a * fall > best) { best = g.a * fall; hc = g.rgb; hd = texture(tDepth, q).r; }
            }
        }
        if (best > 0.01) { c = vec4(hc, best); depth = hd; }
    }
    if (c.a == 0.0) discard;
    gl_FragDepth = depth - 0.00002;
    outColor = c;
})");
        if (!body || !face || !normals || !edges || !monBody || !monNormals) return false;

        // face card corners
        const float q[12] = { -0.5f,-0.5f, 0.5f,-0.5f, 0.5f,0.5f, -0.5f,-0.5f, 0.5f,0.5f, -0.5f,0.5f };
        glGenVertexArrays(1, &quadVao); glGenBuffers(1, &quadVbo);
        glBindVertexArray(quadVao);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        glEnableVertexAttribArray(0);
        glGenVertexArrays(1, &emptyVao);
        glBindVertexArray(0);
        return true;
    }

auto CharacterRenderer::cleanup() -> void {
        for (GLuint p : { body, face, normals, edges, monBody, monNormals, avBody, avNormals }) if (p) glDeleteProgram(p);
        body = face = normals = edges = monBody = monNormals = avBody = avNormals = 0;
        for (auto& [m, g] : monMeshes) { if (g.vbo) glDeleteBuffers(1, &g.vbo); if (g.vao) glDeleteVertexArrays(1, &g.vao); }
        monMeshes.clear();
        if (quadVbo) glDeleteBuffers(1, &quadVbo);
        if (quadVao) glDeleteVertexArrays(1, &quadVao);
        if (emptyVao) glDeleteVertexArrays(1, &emptyVao);
        quadVbo = quadVao = emptyVao = 0;
        freeTargets();
    }

auto CharacterRenderer::draw(const Character& ch, const glm::mat4& viewProj, glm::vec3 feet, glm::vec3 camPos,
              glm::vec3 fogColor, float fogDensity) -> void {
        if (!body || !ch.ready()) return;
        std::array<glm::mat4, BONE_COUNT> mats;
        bodyMatrices(ch, feet, mats);
        for (glm::mat4& m : mats) m = xform * m;
        glEnable(GL_CLIP_DISTANCE0);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
        if (maskPass) glDisable(GL_CULL_FACE);           // (the water's mask: every face, render/WaterMask.h)
        glUseProgram(body);
        glUniform1f(loc(body,"uHitWhite"),ch.effects.white());
        glUniformMatrix4fv(loc(body, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniform3f(loc(body, "uCamPos"), camPos.x, camPos.y, camPos.z);
        glUniform3f(loc(body, "uFogColor"), fogColor.r, fogColor.g, fogColor.b);
        glUniform1f(loc(body, "uFogDensity"), fogDensity);
        glUniform3f(loc(body, "uLightDir"), lightDir.x, lightDir.y, lightDir.z);
        glUniform3f(loc(body, "uSkyTint"), skyTint.x, skyTint.y, skyTint.z);
        glUniform3f(loc(body, "uBlockTint"), blockTint.x, blockTint.y, blockTint.z);
        glUniform4fv(loc(body, "uClip"), 1, glm::value_ptr(clip));
        GLint lm = loc(body, "uModel");
        glBindVertexArray(ch.vao);
        if (!ch.isAvatar() || ch.hasGear()) drawBones(body, ch, mats, lm);
        else glUniform1i(loc(body, "uSkinned"), 0);   // (the held items below: placed by uModel)
        glUniform1f(loc(body,"uHitWhite"),0.f); // hands flash, held items keep their materials
        if (ch.heldCount) {                       // the tool in the right hand
            glBindVertexArray(ch.heldVao);
            glm::mat4 hm = mats[B_WRIST_R] * ch.heldTurn();                 // a thrust turns the item
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(hm));
            glDrawArrays(GL_TRIANGLES, 0, ch.heldCount);
            glBindVertexArray(ch.vao);
        }
        if (ch.offCount) {                        // the off-hand item
            glBindVertexArray(ch.offVao);
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(mats[B_WRIST_L]));
            glDrawArrays(GL_TRIANGLES, 0, ch.offCount);
            glBindVertexArray(ch.vao);
        }
        if (ch.isAvatar()) {                      // an avatar: its own meshes, no face card
            glUseProgram(avBody);
            glUniform1f(loc(avBody,"uHitWhite"),ch.effects.white());
            glUniformMatrix4fv(loc(avBody, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
            glUniform3f(loc(avBody, "uCamPos"), camPos.x, camPos.y, camPos.z);
            glUniform3f(loc(avBody, "uFogColor"), fogColor.r, fogColor.g, fogColor.b);
            glUniform1f(loc(avBody, "uFogDensity"), fogDensity);
            glUniform3f(loc(avBody, "uLightDir"), lightDir.x, lightDir.y, lightDir.z);
            glUniform3f(loc(avBody, "uSkyTint"), skyTint.x, skyTint.y, skyTint.z);
            glUniform3f(loc(avBody, "uBlockTint"), blockTint.x, blockTint.y, blockTint.z);
            glUniform4fv(loc(avBody, "uClip"), 1, glm::value_ptr(clip));
            drawAvatar(avBody, ch, mats, true);
            glDisable(GL_CLIP_DISTANCE0);
            return;
        }
        // face card on the front of the head
        glDisable(GL_CULL_FACE);
        glUseProgram(face);
        glm::mat4 hm = mats[B_HEAD];
        glUniformMatrix4fv(loc(face, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniformMatrix4fv(loc(face, "uModel"), 1, GL_FALSE, glm::value_ptr(hm));
        const CharacterModel& m = ch.getModel();
        glUniform3f(loc(face, "uCenter"), m.faceCenter.x, m.faceCenter.y, m.faceCenter.z);
        glUniform1f(loc(face, "uSize"), m.faceSize);
        glUniform4fv(loc(face, "uClip"), 1, glm::value_ptr(clip));
        {
            glm::vec3 t = glm::min(skyTint * 0.9f + blockTint, glm::vec3(1.2f));
            glUniform1f(loc(face,"uHitWhite"),ch.effects.white());
            glUniform3f(loc(face, "uTint"), t.x, t.y, t.z);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ch.faceNow());
        glUniform1i(loc(face, "uFace"), 0);
        glBindVertexArray(quadVao);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
        glDisable(GL_CLIP_DISTANCE0);
    }

auto CharacterRenderer::drawMonster(const MonsterModel& m, const std::vector<glm::mat4>& skin, const glm::mat4& viewProj,
                     glm::vec3 camPos, glm::vec3 fogColor, float fogDensity, glm::vec4 flash,
                     const MonsterRune* rune) -> void {
        const MonGpu* g = monMesh(m);
        if (!monBody || !g || skin.empty()) return;
        glEnable(GL_CLIP_DISTANCE0);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
        if (maskPass) glDisable(GL_CULL_FACE);
        glUseProgram(monBody);
        glUniformMatrix4fv(loc(monBody, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniform3f(loc(monBody, "uCamPos"), camPos.x, camPos.y, camPos.z);
        glUniform3f(loc(monBody, "uFogColor"), fogColor.r, fogColor.g, fogColor.b);
        glUniform1f(loc(monBody, "uFogDensity"), fogDensity);
        glUniform3f(loc(monBody, "uLightDir"), lightDir.x, lightDir.y, lightDir.z);
        glUniform3f(loc(monBody, "uSkyTint"), skyTint.x, skyTint.y, skyTint.z);
        glUniform3f(loc(monBody, "uBlockTint"), blockTint.x, blockTint.y, blockTint.z);
        glUniform4fv(loc(monBody, "uClip"), 1, glm::value_ptr(clip));
        glUniform4fv(loc(monBody, "uFlash"), 1, glm::value_ptr(flash));
        glUniform1i(loc(monBody, "uRune"), rune && rune->rows ? 1 : 0);
        glUniform4fv(loc(monBody, "uRuneColor"), 1, glm::value_ptr(rune ? glm::vec4(rune->color, rune->eyes) : glm::vec4(0.0f)));
        glUniform1i(loc(monBody, "uRuneGlow"), runeGlow);
        if (rune && rune->rows) {
            glUniform3fv(loc(monBody, "uRuneAt"), 1, glm::value_ptr(rune->at));
            glUniform3fv(loc(monBody, "uRuneR"), 1, glm::value_ptr(rune->right));
            glUniform3fv(loc(monBody, "uRuneU"), 1, glm::value_ptr(rune->up));
            glUniform1f(loc(monBody, "uRuneCell"), rune->cell);
            GLint rows[7];
            for (int i = 0; i < 7; i++) rows[i] = rune->rows[i];
            glUniform1iv(loc(monBody, "uRuneRows[0]"), 7, rows);
        }
        uploadSkin(monBody, skin);
        glBindVertexArray(g->vao);
        glDrawArrays(GL_TRIANGLES, 0, g->count);
        glBindVertexArray(0);
        glDisable(GL_CLIP_DISTANCE0);
    }

auto CharacterRenderer::drawEdges(const std::vector<Placed>& list, const glm::mat4& view, const glm::mat4& proj,
                   int vx, int vy, int vw, int vh, int fbW, int fbH, EdgeStyle style) -> void {
        if (list.empty() || !normals) return;
        if (style.mode == 0) {      // lines off: only glowing figures need the pass
            bool any = false;
            for (const Placed& p : list) any = any || p.glow.a > 0.004f;
            if (!any) return;
        }
        ensureTargets(fbW, fbH);
        GLint prevFbo = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(vx, vy, vw, vh);
        glEnable(GL_SCISSOR_TEST); glScissor(vx, vy, vw, vh);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
        glDisable(GL_BLEND);
        glUseProgram(normals);
        glm::mat4 vp = proj * view;
        glUniformMatrix4fv(loc(normals, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
        glUniformMatrix4fv(loc(normals, "uView"), 1, GL_FALSE, glm::value_ptr(view));
        GLint lm = loc(normals, "uModel");
        GLint lg = loc(normals, "uGlow");
        GLint lc = loc(normals, "uClip");
        glEnable(GL_CLIP_DISTANCE0);
        for (const Placed& p : list) {
            if (p.mon && p.skin) {                     // a monster: its own program
                const MonGpu* g = monMesh(*p.mon);
                if (!g) continue;
                glUseProgram(monNormals);
                glUniformMatrix4fv(loc(monNormals, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
                glUniformMatrix4fv(loc(monNormals, "uView"), 1, GL_FALSE, glm::value_ptr(view));
                glUniform4fv(loc(monNormals, "uGlow"), 1, glm::value_ptr(p.glow));
                glUniform4fv(loc(monNormals, "uClip"), 1, glm::value_ptr(p.clip));
                uploadSkin(monNormals, *p.skin);
                glBindVertexArray(g->vao);
                glDrawArrays(GL_TRIANGLES, 0, g->count);
                glUseProgram(normals);
                continue;
            }
            if (!p.ch || !p.ch->ready()) continue;
            glUniform4fv(lg, 1, glm::value_ptr(p.glow));
            glUniform4fv(lc, 1, glm::value_ptr(p.clip));
            std::array<glm::mat4, BONE_COUNT> mats;
            bodyMatrices(*p.ch, p.feet, mats);
            for (glm::mat4& m : mats) m = p.xform * m;
            if (p.ch->isAvatar()) {                    // an avatar: its own program, then back for its held items
                glUseProgram(avNormals);
                glUniformMatrix4fv(loc(avNormals, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
                glUniformMatrix4fv(loc(avNormals, "uView"), 1, GL_FALSE, glm::value_ptr(view));
                glUniform4fv(loc(avNormals, "uGlow"), 1, glm::value_ptr(p.glow));
                glUniform4fv(loc(avNormals, "uClip"), 1, glm::value_ptr(p.clip));
                drawAvatar(avNormals, *p.ch, mats, false);
                glUseProgram(normals);
                glUniform1i(loc(normals, "uSkinned"), 0);
            }
            glBindVertexArray(p.ch->vao);
            if (!p.ch->isAvatar() || p.ch->hasGear()) drawBones(normals, *p.ch, mats, lm);
            if (p.ch->heldCount) {
                glBindVertexArray(p.ch->heldVao);
                glm::mat4 hm = mats[B_WRIST_R] * p.ch->heldTurn();
                glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(hm));
                glDrawArrays(GL_TRIANGLES, 0, p.ch->heldCount);
            }
            if (p.ch->offCount) {
                glBindVertexArray(p.ch->offVao);
                glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(mats[B_WRIST_L]));
                glDrawArrays(GL_TRIANGLES, 0, p.ch->offCount);
            }
        }
        glDisable(GL_CLIP_DISTANCE0);
        glDisable(GL_CULL_FACE);

        // composite onto the screen, depth-tested against the world
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
        glViewport(vx, vy, vw, vh);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(edges);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texNormal);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, texAlbedo);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, texDepth);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, texGlow);
        glUniform1i(loc(edges, "tGlow"), 3);
        glUniform1i(loc(edges, "tNormal"), 0);
        glUniform1i(loc(edges, "tAlbedo"), 1);
        glUniform1i(loc(edges, "tDepth"), 2);
        glUniform2f(loc(edges, "uInvSize"), 1.0f / fbW, 1.0f / fbH);
        glUniform1i(loc(edges, "uMode"), style.mode);
        glUniform1i(loc(edges, "uColor"), style.color);
        glUniform1f(loc(edges, "uThick"), fbH >= 1000 ? 1.6f : 1.1f);
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
    }

auto CharacterRenderer::drawPreview(const Character& ch, int x, int y, int w, int h, int screenW, int screenH,
                     float turnDeg, EdgeStyle style, float focus, int lighting) -> void {
        if (!body || !ch.ready() || w <= 0 || h <= 0) return;
        GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
        int gy = screenH - y - h;
        glViewport(x, gy, w, h);
        glEnable(GL_SCISSOR_TEST); glScissor(x, gy, w, h);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);

        // The camera is framed for the tallest body (6'0"), not
        // this one, so shorter characters really look shorter.
        // focus 0: the whole body; 1: close on this one's head
        const float frame = 18.0f;
        float tall = ch.getModel().heightIn / 4.0f;
        glm::vec3 target(0.0f, frame * 0.55f + (tall * 0.92f - frame * 0.55f) * focus, 0.0f);
        float dist = frame * (2.3f - 1.6f * focus);
        if (ch.isAvatar()) {
            // Keep the eyes near the centre even on the shorter bases.
            target.y -= focus*0.52f;
            dist *= 1.0f - 0.13f*focus;
        }
        glm::vec3 eye = target + glm::vec3(std::sin(glm::radians(turnDeg)) * dist, frame * (0.25f - 0.17f * focus),
                                           std::cos(glm::radians(turnDeg)) * dist);
        glm::mat4 proj = glm::perspective(glm::radians(32.0f), (float)w / (float)h, 0.5f, 500.0f);
        glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0, 1, 0));
        const auto oldSky=skyTint, oldBlock=blockTint, oldDir=lightDir;
        if (lighting!=3) {
            skyTint=lighting==1 ? glm::vec3(1.15f,0.75f,0.57f) :
                    lighting==2 ? glm::vec3(0.54f,0.61f,0.92f) : glm::vec3(1.0f);
            blockTint=lighting==2 ? glm::vec3(0.11f,0.035f,0.12f) : glm::vec3(0.025f);
            lightDir=glm::normalize(glm::vec3(lighting==1 ? -0.85f : 0.42f,0.58f,0.86f));
        }
        draw(ch, proj * view, glm::vec3(0.0f), eye, glm::vec3(0.0f), 0.0f);
        skyTint=oldSky; blockTint=oldBlock; lightDir=oldDir;
        drawEdges({ { &ch, glm::vec3(0.0f) } }, view, proj, x, gy, w, h, screenW, screenH, style);
        glViewport(vp[0], vp[1], vp[2], vp[3]);
    }

auto CharacterRenderer::drawAvatar(GLuint prog, const Character& ch, const std::array<glm::mat4, BONE_COUNT>& mats, bool colour) -> void {
        std::array<glm::mat4, AV_SKIN> skin;
        std::array<glm::mat4, AJ_COUNT> joints;
        avatarSkin(ch.avShape, ch.getModel(), mats, joints);
        static_assert(AJ_SPINE3==4 && HairFit::rows==10);
        const auto local=glm::inverse(joints[AJ_SPINE3]);
        const auto& fit=ch.hairFit;
        glUniformMatrix4fv(loc(prog,"uChestLocal"),1,GL_FALSE,glm::value_ptr(local));
        glUniform2f(loc(prog,"uHairHeight"),fit.low,fit.high);
        // Bend the silhouette with the animated pelvis and spine.
        glm::vec2 centers[HairFit::rows];
        const auto& rest=ch.avShape.rest;
        for (int i=0;i<HairFit::rows;i++) {
            float y=glm::mix(fit.low,fit.high,i/float(HairFit::rows-1));
            int bone=AJ_PELVIS;
            while (bone<AJ_SPINE2 && y>rest[bone+1].y) ++bone;
            float u=glm::clamp((y-rest[bone].y)/std::max(.001f,rest[bone+1].y-rest[bone].y),0.f,1.f);
            glm::vec4 bind(0,y,0,1);
            glm::vec4 c=local*glm::mix(joints[bone]*bind,joints[bone+1]*bind,u);
            centers[i]={c.x,c.z};
        }
        glUniform2fv(loc(prog,"uHairCenters[0]"),HairFit::rows,glm::value_ptr(centers[0]));
        glm::vec4 arms[4],bend(0);
        glm::vec3 elbows[2];
        for (int i=0;i<2;i++) {
            int arm=i?AJ_UARM_R:AJ_UARM_L;
            auto start=ch.avShape.rest[arm];
            auto end=glm::mix(start,ch.avShape.rest[arm+1],.88f);
            auto armFrame=local*joints[arm];
            elbows[i]=rest[arm+1];
            auto upper=glm::normalize(glm::mat3(armFrame)*(elbows[i]-start));
            auto lower=glm::normalize(glm::mat3(local*joints[arm+1])*(rest[arm+2]-elbows[i]));
            bend[i]=glm::smoothstep(-.8f,.65f,upper.y);
            bend[2+i]=glm::smoothstep(.08f,1.35f,1.f-glm::dot(upper,lower));
            arms[2*i]=armFrame*glm::vec4(start,1);
            arms[2*i].w=fit.radius[i]+.012f;
            arms[2*i+1]=armFrame*glm::vec4(end,1);
        }
        glUniform4fv(loc(prog,"uArmAxis[0]"),4,glm::value_ptr(arms[0]));
        std::copy(joints.begin(), joints.end(), skin.begin());
        int n = AJ_COUNT;
        if (ch.hairDt>0) {
            float scale=std::max(glm::length(glm::vec3(joints[AJ_HEAD][0])),1e-5f);
            glm::vec3 air=ch.breeze-glm::clamp(ch.travelVelocity/scale,glm::vec3(-6),glm::vec3(6))*2.f;
            ch.cloth.step(ch.avShape,joints,ch.hairDt,air);
            ch.shirtHem.step(ch.avShape,joints,ch.hairDt,air);
            ch.fringeSim.step(joints[AJ_HEAD],{},ch.hairDt,air*.65f);
            ch.mantleSim.step(joints[AJ_SPINE3],{},ch.hairDt,air*ch.mantleDrag);
            if (ch.hairSim.bones() || ch.lockSim.bones()) {
                std::vector<glm::vec4> sph;
                sph.reserve(20+ch.hairSph.size());
                // Give chain joints time to turn over the fitted back before
                // the shader resolves individual strand edges.
                if (ch.hasGear()) for (int row=2;row<=6;row++) {
                    float depth=fit.planes[2*row].w;
                    if (depth<.16f) continue;
                    float y=glm::mix(fit.low,fit.high,float(row)/(HairFit::rows-1));
                    float r=std::min(.084f,depth*.43f);
                    for (float x:{-.052f,.052f}) {
                        glm::vec3 p=joints[AJ_SPINE3]*glm::vec4(centers[row].x+x,y,centers[row].y-depth+r,1);
                        sph.emplace_back(p,r*scale);
                    }
                }
                // Overlap shoulder and upper-arm spheres along each posed humerus.
                for (int arm:{AJ_UARM_L,AJ_UARM_R}) {
                    auto a=ch.avShape.rest[arm], b=ch.avShape.rest[arm+1];
                    for(int i=0;i<4;i++) {
                        glm::vec3 p=joints[arm]*glm::vec4(glm::mix(a,b,.22f*i),1);
                        sph.emplace_back(p,(ch.hairFit.radius[arm==AJ_UARM_R]+.005f-.003f*i)*scale);
                    }
                }
                ch.lockSim.step(joints[AJ_HEAD],sph,ch.hairDt,air);
                for (const HairSphere& s:ch.hairSph)
                    sph.emplace_back(glm::vec3(joints[s.joint]*glm::vec4(s.c,1)),s.r*scale);
                ch.hairSim.step(joints[AJ_HEAD],sph,ch.hairDt,air);
            }
        }
        if (const int hb=ch.hairSim.bones();hb>0) {
            const auto& L = ch.hairSim.local();
            for (int i = 0; i < hb && AJ_COUNT + i < AV_SKIN; i++) skin[(size_t)(AJ_COUNT + i)] = joints[AJ_HEAD] * L[(size_t)i];
            n = std::min(AV_SKIN, AJ_COUNT + hb);
        }
        if (ch.groomFringe) skin[n++]=joints[AJ_HEAD]*ch.fringeSim.local()[0];
        // The mantle has its own moving surface outside the fitted back.
        // Evaluate its guides via the same local matrices used by portal copies.
        auto planes=fit.planes;
        for (size_t i=0;i<ch.mantleSim.local().size();i+=2) {
            const auto& guide=ch.mantleSim.guide(int(i/2));
            for (int segment=0;segment<2;segment++) {
                auto& matrix=ch.mantleSim.local()[i+segment];
                auto a=matrix*glm::vec4(guide[segment],1);
                auto b=matrix*glm::vec4(guide[segment+1],1);
                for (int row=0;row<HairFit::rows;row++) {
                    float y=glm::mix(fit.low,fit.high,row/float(HairFit::rows-1));
                    if (y>a.y || y<b.y || a.y-b.y<.001f) continue;
                    auto p=glm::mix(a,b,(a.y-y)/(a.y-b.y));
                    float depth=centers[row].y-p.z+.018f;
                    float edge=(depth+std::abs(p.x)*2.f)*.707107f;
                    auto& diagonal=planes[2*row+1];
                    planes[2*row].w=std::max(planes[2*row].w,depth);
                    diagonal.y=std::max(diagonal.y,edge);
                    diagonal.z=std::max(diagonal.z,edge);
                }
            }
        }
        glUniform4fv(loc(prog,"uHairPlanes[0]"),20,glm::value_ptr(planes[0]));
        glm::vec3 hem[2]={glm::vec3(0),glm::vec3(0)};
        if (ch.shirtHem.points.size()==2)
            for (int i=0;i<2;i++) hem[i]=ch.shirtHem.points[i].offset;
        glUniform3fv(loc(prog,"uHem[0]"),2,glm::value_ptr(hem[0]));
        glUniform3fv(loc(prog,"uElbows[0]"),2,glm::value_ptr(elbows[0]));
        glUniform4fv(loc(prog,"uBend"),1,glm::value_ptr(bend));
        float crouch=glm::smoothstep(.03f,.45f,1.f-(local*joints[AJ_PELVIS])[1].y);
        const auto& appearance=ch.appearance();
        glUniform4f(loc(prog,"uTorso"),rest[AJ_PELVIS].y,rest[AJ_NECK].y,crouch,
                    ch.shirtHem.points.empty()?0.f:.012f);
        if (colour) {
            const auto& style=appearance.style;
            for(int i=0;i<2;i++) {
                auto rgb=glm::vec3(style.tintRGB[i])/255.f;
                glUniform4f(loc(prog,i?"uTips":"uRoots"),rgb.r,rgb.g,rgb.b,float(style.tintOn[i]));
            }
        }
        ch.hairDt=0;
        glUniformMatrix4fv(loc(prog, "uSkin"), n, GL_FALSE, glm::value_ptr(skin[0]));
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(loc(prog, "uTex"), 0);
        for (const Character::AvPart& p : ch.avParts) {
            // The accessory batch is last and can reuse the hairstyle matrix slots.
            if (p.accessory && (ch.accessoryFringe || ch.lockSim.bones() || ch.mantleSim.bones() || !ch.cloth.points.empty())) {
                int next=AJ_COUNT;
                for (auto& m:ch.lockSim.local()) skin[next++]=joints[AJ_HEAD]*m;
                for (auto& m:ch.mantleSim.local()) skin[next++]=joints[AJ_SPINE3]*m;
                for (const auto& driver:ch.cloth.points)
                    skin[next++]=glm::translate(joints[driver.parent],driver.offset);
                if (ch.accessoryFringe) skin[next++]=joints[AJ_HEAD]*ch.fringeSim.local()[0];
                glUniformMatrix4fv(loc(prog,"uSkin"),next,GL_FALSE,glm::value_ptr(skin[0]));
            }
            glUniform2f(loc(prog,"uBand"),p.hairLow,p.hairHigh);
            bool sheet = p.kind == AvatarPart::Hair || p.kind == AvatarPart::Cap || p.kind == AvatarPart::Wear || p.kind == AvatarPart::Shoes;
            if (sheet || maskPass) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
            glBindTexture(GL_TEXTURE_2D, p.kind == AvatarPart::Face ? ch.avFaceNow() : p.tex);
            if (colour) {
                glUniform1i(loc(prog,"uPainted"),paintedAvatars ? (p.kind==AvatarPart::Face ? 2 : 1) : 0);
                glUniform1i(loc(prog,"uBaked"),p.kind==AvatarPart::Hair || p.kind==AvatarPart::Cap ? 1 : 0);
            }
            else {   // (a line where hair meets skin, shoes or clothes: the parts differ; not between body and face)
                float part = p.kind == AvatarPart::Hair || p.kind == AvatarPart::Cap ? 201.0f : p.kind == AvatarPart::Shoes ? 202.0f :
                             p.kind == AvatarPart::Wear ? 203.0f : 200.0f;
                glUniform1f(loc(prog, "uPart"), part);
            }
            glBindVertexArray(p.vao);
            bool wire=ch.fitView==1 && p.kind==AvatarPart::Wear;
            if(wire) glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
            glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, nullptr);
            if(wire) glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
        }
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
    }

auto CharacterRenderer::monMesh(const MonsterModel& m) -> const MonGpu* {
        auto it = monMeshes.find(&m);
        if (it != monMeshes.end()) return it->second.count ? &it->second : nullptr;
        MonGpu& g = monMeshes[&m];
        if (m.verts.empty()) return nullptr;
        glGenVertexArrays(1, &g.vao); glGenBuffers(1, &g.vbo);
        glBindVertexArray(g.vao);
        glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m.verts.size() * sizeof(MonsterVertex)), m.verts.data(), GL_STATIC_DRAW);
        const GLsizei st = sizeof(MonsterVertex);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (void*)offsetof(MonsterVertex, x));
        glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(MonsterVertex, nx));
        glVertexAttribPointer(2, 3, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(MonsterVertex, r));
        glVertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, st, (void*)offsetof(MonsterVertex, bone));
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(MonsterVertex, weight));
        glVertexAttribIPointer(5, 1, GL_UNSIGNED_BYTE, st, (void*)offsetof(MonsterVertex, pad1));
        for (int i = 0; i < 6; i++) glEnableVertexAttribArray(i);
        glBindVertexArray(0);
        g.count = (GLsizei)m.verts.size();
        return &g;
    }

auto CharacterRenderer::drawBones(GLuint prog, const Character& ch, const std::array<glm::mat4, BONE_COUNT>& mats, GLint lm) -> void {
        bool run = BONE_COUNT == 15;
        for (int b = 1; b < BONE_COUNT && run; b++) run = ch.first[b] == ch.first[b - 1] + ch.count[b - 1];
        if (run) {
            GLint f[BONE_COUNT];
            for (int b = 0; b < BONE_COUNT; b++) f[b] = ch.first[b];
            glUniform1i(loc(prog, "uSkinned"), 1);
            glUniformMatrix4fv(loc(prog, "uBones"), BONE_COUNT, GL_FALSE, glm::value_ptr(mats[0]));
            glUniform1iv(loc(prog, "uFirst"), BONE_COUNT, f);
            const GLsizei total = ch.first[BONE_COUNT - 1] + ch.count[BONE_COUNT - 1] - ch.first[0];
            if (total > 0) glDrawArrays(GL_TRIANGLES, ch.first[0], total);
            glUniform1i(loc(prog, "uSkinned"), 0);
            return;
        }
        for (int b = 0; b < BONE_COUNT; b++) {
            if (!ch.count[b]) continue;
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(mats[b]));
            glDrawArrays(GL_TRIANGLES, ch.first[b], ch.count[b]);
        }
    }

auto CharacterRenderer::ensureTargets(int w, int h) -> void {
        if (fbo && w == fbW && h == fbH) return;
        freeTargets();
        fbW = w; fbH = h;
        auto tex = [&](GLuint& t, GLint internal, GLenum fmt, GLenum type) {
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        };
        tex(texNormal, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        tex(texAlbedo, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        tex(texGlow, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        tex(texDepth, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT);
        GLint before = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);    // (put back after: the scene may be drawing into its own target)
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texNormal, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, texAlbedo, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, texGlow, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texDepth, 0);
        const GLenum bufs[3] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2 };
        glDrawBuffers(3, bufs);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "CharacterRenderer: edge buffer incomplete\n";
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)before);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

auto CharacterRenderer::freeTargets() -> void {
        if (fbo) glDeleteFramebuffers(1, &fbo);
        GLuint t[4] = { texNormal, texAlbedo, texDepth, texGlow };
        for (GLuint x : t) if (x) glDeleteTextures(1, &x);
        fbo = texNormal = texAlbedo = texDepth = texGlow = 0;
        fbW = fbH = 0;
    }

auto CharacterRenderer::compile(GLenum type, const char* src) -> GLuint {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "CharacterRenderer: shader error: " << log << "\n";
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

auto CharacterRenderer::link(const char* vs, const char* fs) -> GLuint {
        GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) return 0;
        GLuint p = glCreateProgram();
        glAttachShader(p, v); glAttachShader(p, f);
        glLinkProgram(p);
        glDeleteShader(v); glDeleteShader(f);
        GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { std::cerr << "CharacterRenderer: link failed\n"; glDeleteProgram(p); return 0; }
        return p;
    }
