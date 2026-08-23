#include "esm4npcanimation.hpp"

#include <algorithm>

#include <osg/Texture2D>
#include <osg/TriangleIndexFunctor>

#include <components/debug/debuglog.hpp>

#include <components/esm4/loadarma.hpp>
#include <components/esm4/loadarmo.hpp>
#include <components/esm4/loadclot.hpp>
#include <components/esm4/loadeyes.hpp>
#include <components/esm4/loadhair.hpp>
#include <components/esm4/loadhdpt.hpp>
#include <components/esm4/loadnpc.hpp>
#include <components/esm4/loadrace.hpp>

#include <components/facegen/egmfile.hpp>
#include <components/facegen/egtfile.hpp>
#include <components/misc/resourcehelpers.hpp>
#include <components/misc/strings/lower.hpp>
#include <components/resource/facegenfilemanager.hpp>
#include <components/resource/imagemanager.hpp>
#include <components/resource/resourcesystem.hpp>
#include <components/resource/scenemanager.hpp>
#include <components/sceneutil/attach.hpp>
#include <components/sceneutil/controller.hpp>
#include <components/sceneutil/riggeometry.hpp>
#include <components/sceneutil/skeleton.hpp>
#include <components/sceneutil/visitor.hpp>
#include <components/vfs/manager.hpp>

#include "../mwbase/environment.hpp"
#include "../mwclass/esm4npc.hpp"
#include "../mwworld/esmstore.hpp"

namespace MWRender
{
    namespace
    {
        // FNV's skeleton.nif carries a NiTransformController on every bone plus
        // vis/morph controllers: the Gamebryo export rig's controller set, which
        // vanilla drives through NiControllerManager by swapping interpolators
        // in from kf sequences. OpenMW instead clones kf controllers directly
        // onto the bones, so the embedded ones must go — left in place,
        // Animation's controller-source assignment wakes them the moment any
        // animation plays and they override every bone with the rig's own
        // curves (visibly: rigid head parts swing off the face).
        class RemoveControllerCallbacksVisitor : public osg::NodeVisitor
        {
        public:
            RemoveControllerCallbacksVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Node& node) override
            {
                osg::Callback* callback = node.getUpdateCallback();
                while (callback != nullptr)
                {
                    osg::Callback* next = callback->getNestedCallback();
                    if (dynamic_cast<SceneUtil::Controller*>(callback) != nullptr)
                        node.removeUpdateCallback(callback);
                    callback = next;
                }
                traverse(node);
            }
        };

        class CollectRigGeometriesVisitor : public osg::NodeVisitor
        {
        public:
            struct CollectedRig
            {
                osg::ref_ptr<SceneUtil::RigGeometry> mRig;
                // Statesets of the rig's ancestors, outermost first: textures and
                // materials often sit on parent groups rather than the drawable.
                std::vector<osg::ref_ptr<osg::StateSet>> mInheritedState;
            };

            CollectRigGeometriesVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Drawable& drawable) override
            {
                auto* rig = dynamic_cast<SceneUtil::RigGeometry*>(&drawable);
                if (rig == nullptr)
                    return;
                CollectedRig& collected = mRigs.emplace_back();
                collected.mRig = rig;
                for (osg::Node* node : getNodePath())
                    if (node != &drawable && node->getStateSet() != nullptr)
                        collected.mInheritedState.emplace_back(node->getStateSet());
            }

            std::vector<CollectedRig> mRigs;
        };
    }

    ESM4NpcAnimation::ESM4NpcAnimation(
        const MWWorld::Ptr& ptr, osg::ref_ptr<osg::Group> parentNode, Resource::ResourceSystem* resourceSystem)
        : Animation(ptr, std::move(parentNode), resourceSystem)
    {
        const VFS::Path::Normalized model = mPtr.getClass().getCorrectedModel(mPtr);
        setObjectRoot(model, true, true, false);

        const ESM4::Npc* traits = MWClass::ESM4Npc::getTraitsRecord(mPtr);
        const bool isFonv = traits != nullptr && traits->mIsFONV;
        if (isFonv && mObjectRoot != nullptr)
        {
            RemoveControllerCallbacksVisitor removeControllers;
            mObjectRoot->accept(removeControllers);
        }

        updateParts();

        if (isFonv)
            addFonvAnimSources(model.value());
    }

    void ESM4NpcAnimation::addFonvAnimSources(const std::string& baseModel)
    {
        // Stance-neutral idle and turns: their sequences are named Idle/
        // TurnLeft/TurnRight, which lowercase straight to valid group tokens.
        // Weapon-stance variants come with the combat milestone.
        constexpr VFS::Path::NormalizedView locomotion("meshes/characters/_male/locomotion");
        for (std::string_view name : { "mtidle.kf", "mtturnleft.kf", "mtturnright.kf" })
        {
            VFS::Path::Normalized path(locomotion);
            path /= name;
            addSingleAnimSource(path, baseModel);
        }

        // Gait files live in per-sex subdirectories and reuse the sequence
        // names Forward/FastForward/..., which must be mapped onto the group
        // tokens the CharacterController requests.
        static const std::pair<std::string_view, std::map<std::string, std::string, std::less<>>> gaits[] = {
            { "mtforward.kf", { { "forward", "walkforward" } } },
            { "mtbackward.kf", { { "backward", "walkback" } } },
            { "mtleft.kf", { { "left", "walkleft" } } },
            { "mtright.kf", { { "right", "walkright" } } },
            { "mtfastforward.kf", { { "fastforward", "runforward" } } },
            { "mtfastbackward.kf", { { "fastbackward", "runback" } } },
            { "mtfastleft.kf", { { "fastleft", "runleft" } } },
            { "mtfastright.kf", { { "fastright", "runright" } } },
        };
        const std::string_view sexDir = MWClass::ESM4Npc::isFemale(mPtr) ? "female" : "male";
        for (const auto& [name, renames] : gaits)
        {
            VFS::Path::Normalized path(locomotion);
            path /= sexDir;
            path /= name;
            addSingleAnimSource(path, baseModel, &renames);
        }

        // Furniture-use set: per-direction chair enters/exits, stool
        // enter/exit and the seated loops, mapped from their SpecialIdle_*/
        // DynamicIdle_* sequence names onto the group tokens AiUseFurniture
        // requests. The seated loops have plain start/end keys; they loop via
        // the sitloop/stoolloop entries in Animation::isLoopingAnimation.
        constexpr VFS::Path::NormalizedView idleAnims("meshes/characters/_male/idleanims");
        static const std::pair<std::string_view, std::map<std::string, std::string, std::less<>>> furnitureAnims[] = {
            { "chair_forwardenter.kf", { { "specialidle_chair_forwardenter", "sitenterfront" } } },
            { "chair_leftenter.kf", { { "specialidle_chair_leftenter", "sitenterleft" } } },
            { "chair_rightenter.kf", { { "specialidle_chair_rightenter", "sitenterright" } } },
            { "chair_backenter.kf", { { "specialidle_chair_backenter", "sitenterback" } } },
            { "chair_forwardexit.kf", { { "specialidle_chair_forwardexit", "sitexitfront" } } },
            { "chair_leftexit.kf", { { "specialidle_chair_leftexit", "sitexitleft" } } },
            { "chair_rightexit.kf", { { "specialidle_chair_rightexit", "sitexitright" } } },
            { "chair_backexit.kf", { { "specialidle_chair_backexit", "sitexitback" } } },
            { "dynamicidle_sit.kf", { { "dynamicidle_sit", "sitloop" } } },
            { "stoolenter.kf", { { "specialidle_stoolenter", "stoolenter" } } },
            { "stoolexit.kf", { { "specialidle_stoolexit", "stoolexit" } } },
            { "dynamicidle_sitstool.kf", { { "dynamicidle_sitstool", "stoolloop" } } },
        };
        for (const auto& [name, renames] : furnitureAnims)
        {
            VFS::Path::Normalized path(idleAnims);
            path /= name;
            addSingleAnimSource(path, baseModel, &renames);
        }
    }

    void ESM4NpcAnimation::updateParts()
    {
        if (mObjectRoot == nullptr)
            return;
        const ESM4::Npc* traits = MWClass::ESM4Npc::getTraitsRecord(mPtr);
        if (traits == nullptr)
            return;
        if (traits->mIsTES4)
            updatePartsTES4(*traits);
        else if (traits->mIsFONV)
            updatePartsFONV(*traits);
        else
        {
            // There is no easy way to distinguish TES5 and FO3.
            // In case of FO3 the function shouldn't crash the game and will
            // only lead to the NPC not being rendered.
            updatePartsTES5(*traits);
        }
    }

    namespace
    {
        struct AccumulateFaceNormals
        {
            const osg::Vec3Array* mVerts = nullptr;
            osg::Vec3Array* mNormals = nullptr;

            void operator()(unsigned int a, unsigned int b, unsigned int c)
            {
                if (a == b || b == c || a == c)
                    return;
                // Cross product length is twice the triangle area, giving area weighting.
                const osg::Vec3f normal = ((*mVerts)[b] - (*mVerts)[a]) ^ ((*mVerts)[c] - (*mVerts)[a]);
                (*mNormals)[a] += normal;
                (*mNormals)[b] += normal;
                (*mNormals)[c] += normal;
            }
        };

        // FaceGen morphs displace vertices, so lighting needs refreshed normals; the
        // FO3/FNV head meshes have no UV seam splits, making per-vertex recomputation
        // artifact-free. Falls back to the source normal for degenerate vertices.
        void recomputeNormals(osg::Geometry& geometry, const osg::Vec3Array& verts, const osg::Vec3Array& sourceNormals,
            osg::Vec3Array& normals)
        {
            osg::TriangleIndexFunctor<AccumulateFaceNormals> functor;
            functor.mVerts = &verts;
            functor.mNormals = &normals;
            geometry.accept(functor);
            for (std::size_t i = 0; i < normals.size(); ++i)
            {
                if (normals[i].normalize() == 0.f)
                    normals[i] = sourceNormals[i];
            }
        }

        // Base for visitors that swap shared template drawables for per-instance
        // clones. Plain (non-rig) drawables are shared with the cached template, so
        // they can't be modified, only replaced — and only under the parent on the
        // visitor's own traversal path; other parents belong to the template.
        class ReplaceDrawablesVisitor : public osg::NodeVisitor
        {
        public:
            ReplaceDrawablesVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            // Drawables can't be replaced mid-traversal; call after accept().
            void finish()
            {
                for (const auto& [parent, oldGeometry, newGeometry] : mReplacements)
                    parent->replaceChild(oldGeometry, newGeometry);
                mReplacements.clear();
            }

        protected:
            void recordReplacement(osg::Geometry* oldGeometry, osg::ref_ptr<osg::Geometry> newGeometry)
            {
                if (osg::Group* parent
                    = getNodePath().size() >= 2 ? (*(getNodePath().rbegin() + 1))->asGroup() : nullptr)
                    mReplacements.emplace_back(parent, oldGeometry, std::move(newGeometry));
            }

        private:
            std::vector<std::tuple<osg::Group*, osg::ref_ptr<osg::Geometry>, osg::ref_ptr<osg::Geometry>>>
                mReplacements;
        };

        // Replaces geometry vertex data with FaceGen-morphed copies. Template
        // drawables are shared between instances, so this always swaps in a fresh
        // copy owned by the current instance, like SceneUtil::RigGeometry does:
        // shallow-copy the geometry and give replaced arrays their own buffer
        // object (the template outlives the instance, keeping shared arrays valid).
        class ApplyFaceGenMorphsVisitor : public ReplaceDrawablesVisitor
        {
        public:
            ApplyFaceGenMorphsVisitor(
                const FaceGen::EgmFile& egm, std::span<const float> sym, std::span<const float> asym)
                : mEgm(egm)
                , mSym(sym)
                , mAsym(asym)
            {
            }

            void apply(osg::Drawable& drawable) override
            {
                if (auto* rig = dynamic_cast<SceneUtil::RigGeometry*>(&drawable))
                {
                    if (osg::ref_ptr<osg::Geometry> morphed = morph(rig->getSourceGeometry()))
                        rig->setSourceGeometry(morphed);
                }
                else if (auto* geometry = dynamic_cast<osg::Geometry*>(&drawable))
                {
                    if (osg::ref_ptr<osg::Geometry> morphed = morph(geometry))
                        recordReplacement(geometry, std::move(morphed));
                }
            }

        private:
            osg::ref_ptr<osg::Geometry> morph(osg::Geometry* source) const
            {
                if (source == nullptr)
                    return nullptr;
                const auto* verts = dynamic_cast<const osg::Vec3Array*>(source->getVertexArray());
                if (verts == nullptr)
                    return nullptr;
                if (verts->size() > mEgm.getVertexCount())
                {
                    Log(Debug::Warning) << "FaceGen basis has " << mEgm.getVertexCount()
                                        << " vertices but the mesh has " << verts->size() << "; not morphing";
                    return nullptr;
                }
                osg::ref_ptr<osg::Geometry> morphed = new osg::Geometry(*source, osg::CopyOp::SHALLOW_COPY);
                osg::ref_ptr<osg::VertexBufferObject> vbo = new osg::VertexBufferObject;
                osg::ref_ptr<osg::Vec3Array> newVerts = new osg::Vec3Array(*verts, osg::CopyOp::DEEP_COPY_ALL);
                newVerts->setVertexBufferObject(vbo);
                mEgm.applyDeltas(*newVerts, mSym, mAsym);
                morphed->setVertexArray(newVerts);
                if (const auto* normals = dynamic_cast<const osg::Vec3Array*>(source->getNormalArray());
                    normals != nullptr && normals->size() == newVerts->size())
                {
                    osg::ref_ptr<osg::Vec3Array> newNormals = new osg::Vec3Array(normals->size());
                    recomputeNormals(*morphed, *newVerts, *normals, *newNormals);
                    newNormals->setVertexBufferObject(vbo);
                    morphed->setNormalArray(newNormals, osg::Array::BIND_PER_VERTEX);
                }
                morphed->dirtyBound();
                return morphed;
            }

            const FaceGen::EgmFile& mEgm;
            std::span<const float> mSym;
            std::span<const float> mAsym;
        };

        bool hasNonZero(const std::vector<float>& values)
        {
            return std::any_of(values.begin(), values.end(), [](float v) { return v != 0.f; });
        }

        // Inserts a suffix before the extension: "a/b.dds" + "_n" -> "a/b_n.dds".
        VFS::Path::Normalized textureVariant(const VFS::Path::Normalized& texture, std::string_view suffix)
        {
            std::string value{ texture.value() };
            const std::size_t pos = value.rfind('.');
            if (pos == std::string::npos)
                return {};
            value.insert(pos, suffix);
            return VFS::Path::Normalized(value);
        }

        // FO3/FNV hair and eye meshes are shared between styles; the hair/eyes
        // record's texture carries the style (for hair its alpha channel masks the
        // visible regions out of the generic mesh). Swap the mesh's stock texture
        // set for the record's on a per-instance stateset copy.
        class ReplacePartTexturesVisitor : public ReplaceDrawablesVisitor
        {
        public:
            ReplacePartTexturesVisitor(Resource::ResourceSystem& resourceSystem, VFS::Path::NormalizedView diffuse)
                : mResourceSystem(resourceSystem)
                , mDiffuse(diffuse)
            {
            }

            // The texture stateset may sit on the shape's parent node rather than
            // the drawable itself, so both are inspected. Attach() deep-copies
            // nodes per instance, making node statesets safe to swap here.
            void apply(osg::Node& node) override
            {
                if (osg::ref_ptr<osg::StateSet> replaced = replaceTextures(node.getStateSet()))
                    node.setStateSet(replaced);
                traverse(node);
            }

            void apply(osg::Drawable& drawable) override
            {
                osg::ref_ptr<osg::StateSet> replaced = replaceTextures(drawable.getStateSet());
                if (replaced == nullptr)
                    return;
                // RigGeometry drawables are per-instance copies, but plain drawables
                // are shared with the cached template: swap in a clone instead.
                if (dynamic_cast<SceneUtil::RigGeometry*>(&drawable) != nullptr)
                {
                    drawable.setStateSet(replaced);
                    return;
                }
                auto* geometry = dynamic_cast<osg::Geometry*>(&drawable);
                if (geometry == nullptr)
                    return;
                osg::ref_ptr<osg::Geometry> clone = new osg::Geometry(*geometry, osg::CopyOp::SHALLOW_COPY);
                clone->setStateSet(replaced);
                recordReplacement(geometry, std::move(clone));
            }

        private:
            osg::ref_ptr<osg::StateSet> replaceTextures(const osg::StateSet* stateset) const
            {
                if (stateset == nullptr)
                    return nullptr;
                osg::ref_ptr<osg::StateSet> newStateset;
                const unsigned int units = static_cast<unsigned int>(stateset->getTextureAttributeList().size());
                for (unsigned int unit = 0; unit < units; ++unit)
                {
                    const auto* texture = dynamic_cast<const osg::Texture2D*>(
                        stateset->getTextureAttribute(unit, osg::StateAttribute::TEXTURE));
                    if (texture == nullptr || texture->getImage() == nullptr)
                        continue;
                    const std::string& current = texture->getImage()->getFileName();
                    VFS::Path::Normalized replacement = mDiffuse;
                    for (std::string_view suffix : { "_n", "_hl" })
                        if (current.find(std::string(suffix) + ".") != std::string::npos)
                            replacement = textureVariant(mDiffuse, suffix);
                    if (replacement.value().empty() || !mResourceSystem.getVFS()->exists(replacement))
                        continue;
                    osg::ref_ptr<osg::Texture2D> newTexture = new osg::Texture2D(*texture, osg::CopyOp::SHALLOW_COPY);
                    newTexture->setImage(mResourceSystem.getImageManager()->getImage(replacement));
                    if (newStateset == nullptr)
                        newStateset = new osg::StateSet(*stateset, osg::CopyOp::SHALLOW_COPY);
                    newStateset->setTextureAttributeAndModes(unit, newTexture, osg::StateAttribute::ON);
                }
                return newStateset;
            }

            Resource::ResourceSystem& mResourceSystem;
            VFS::Path::Normalized mDiffuse;
        };

        // FO3/FNV hair meshes carry a vertex-colour array the shaders multiply into
        // the diffuse (it bakes greenish shading), which is why a material override
        // can't recolour them. Vanilla's hair shader ignores it and modulates the
        // grayscale texture with the NPC's hair colour instead; emulate that by
        // rebuilding a per-instance copy holding the hair colour flat.
        class TintVertexColoursVisitor : public ReplaceDrawablesVisitor
        {
        public:
            explicit TintVertexColoursVisitor(const osg::Vec3f& colour)
                : mColour(colour)
            {
            }

            void apply(osg::Drawable& drawable) override
            {
                if (auto* rig = dynamic_cast<SceneUtil::RigGeometry*>(&drawable))
                {
                    if (osg::ref_ptr<osg::Geometry> tinted = tint(rig->getSourceGeometry()))
                        rig->setSourceGeometry(tinted);
                }
                else if (auto* geometry = dynamic_cast<osg::Geometry*>(&drawable))
                {
                    if (osg::ref_ptr<osg::Geometry> tinted = tint(geometry))
                        recordReplacement(geometry, std::move(tinted));
                }
            }

        private:
            osg::ref_ptr<osg::Geometry> tint(osg::Geometry* source) const
            {
                if (source == nullptr)
                    return nullptr;
                const auto* colours = dynamic_cast<const osg::Vec4Array*>(source->getColorArray());
                if (colours == nullptr)
                    return nullptr;
                osg::ref_ptr<osg::Geometry> tinted = new osg::Geometry(*source, osg::CopyOp::SHALLOW_COPY);
                osg::ref_ptr<osg::Vec4Array> newColours = new osg::Vec4Array(*colours, osg::CopyOp::DEEP_COPY_ALL);
                newColours->setVertexBufferObject(new osg::VertexBufferObject);
                for (osg::Vec4f& colour : *newColours)
                {
                    colour.x() = mColour.x();
                    colour.y() = mColour.y();
                    colour.z() = mColour.z();
                }
                tinted->setColorArray(newColours, osg::Array::BIND_PER_VERTEX);
                return tinted;
            }

            osg::Vec3f mColour;
        };

        // Bakes the FaceGen texture tint (FGTS) into a copy of the part's diffuse
        // texture. Statesets sit on per-instance nodes or RigGeometry drawables,
        // which can be updated in place; plain drawables are shared with the
        // template and get swapped for a clone carrying the baked stateset.
        class ApplyFaceGenTintVisitor : public ReplaceDrawablesVisitor
        {
        public:
            ApplyFaceGenTintVisitor(const FaceGen::EgtFile& egt, std::span<const float> coefficients)
                : mEgt(egt)
                , mCoefficients(coefficients)
            {
            }

            void apply(osg::Node& node) override
            {
                if (osg::ref_ptr<osg::StateSet> baked = bake(node.getStateSet()))
                    node.setStateSet(baked);
                traverse(node);
            }

            void apply(osg::Drawable& drawable) override
            {
                osg::ref_ptr<osg::StateSet> baked = bake(drawable.getStateSet());
                if (baked == nullptr)
                    return;
                if (dynamic_cast<SceneUtil::RigGeometry*>(&drawable) != nullptr)
                {
                    drawable.setStateSet(baked);
                    return;
                }
                auto* geometry = dynamic_cast<osg::Geometry*>(&drawable);
                if (geometry == nullptr)
                    return;
                osg::ref_ptr<osg::Geometry> replaced = new osg::Geometry(*geometry, osg::CopyOp::SHALLOW_COPY);
                replaced->setStateSet(baked);
                recordReplacement(geometry, std::move(replaced));
            }

        private:
            osg::ref_ptr<osg::StateSet> bake(const osg::StateSet* stateset) const
            {
                if (stateset == nullptr)
                    return nullptr;
                const auto* texture = dynamic_cast<const osg::Texture2D*>(
                    stateset->getTextureAttribute(0, osg::StateAttribute::TEXTURE));
                if (texture == nullptr || texture->getImage() == nullptr)
                    return nullptr;
                osg::ref_ptr<osg::Image> baked = mEgt.apply(*texture->getImage(), mCoefficients);
                if (baked == nullptr)
                {
                    Log(Debug::Warning) << "Could not bake FaceGen tint for " << texture->getImage()->getFileName();
                    return nullptr;
                }
                osg::ref_ptr<osg::Texture2D> newTexture = new osg::Texture2D(*texture, osg::CopyOp::SHALLOW_COPY);
                newTexture->setImage(baked);
                osg::ref_ptr<osg::StateSet> newStateset = new osg::StateSet(*stateset, osg::CopyOp::SHALLOW_COPY);
                newStateset->setTextureAttributeAndModes(0, newTexture, osg::StateAttribute::ON);
                return newStateset;
            }

            const FaceGen::EgtFile& mEgt;
            std::span<const float> mCoefficients;
        };
    }

    void ESM4NpcAnimation::applyFaceGenMorphs(osg::Node* partNode, std::string_view model, const ESM4::Npc& traits)
    {
        const VFS::Path::Normalized meshPath = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(model));
        Resource::FaceGenFileManager* manager = mResourceSystem->getFaceGenFileManager();

        // With all shape coefficients zero the morph is an identity; skip the
        // vertex copies and normal recomputation and keep the authored mesh.
        if (hasNonZero(traits.mSymShapeModeCoefficients) || hasNonZero(traits.mAsymShapeModeCoefficients))
        {
            VFS::Path::Normalized egmPath = meshPath;
            if (egmPath.changeExtension(VFS::Path::ExtensionView("egm")))
            {
                if (std::shared_ptr<const FaceGen::EgmFile> egm = manager->getEgm(egmPath))
                {
                    ApplyFaceGenMorphsVisitor visitor(
                        *egm, traits.mSymShapeModeCoefficients, traits.mAsymShapeModeCoefficients);
                    partNode->accept(visitor);
                    visitor.finish();
                }
            }
        }

        if (!hasNonZero(traits.mSymTextureModeCoefficients))
            return;
        VFS::Path::Normalized egtPath = meshPath;
        if (!egtPath.changeExtension(VFS::Path::ExtensionView("egt")))
            return;
        if (std::shared_ptr<const FaceGen::EgtFile> egt = manager->getEgt(egtPath))
        {
            ApplyFaceGenTintVisitor tintVisitor(*egt, traits.mSymTextureModeCoefficients);
            partNode->accept(tintVisitor);
            tintVisitor.finish();
        }
    }

    osg::ref_ptr<osg::Node> ESM4NpcAnimation::insertPart(std::string_view model, osg::Group* rigidParent)
    {
        if (model.empty())
            return nullptr;
        const VFS::Path::Normalized path = Misc::ResourceHelpers::correctMeshPath(VFS::Path::Normalized(model));
        Resource::SceneManager* sceneManager = mResourceSystem->getSceneManager();
        osg::ref_ptr<const osg::Node> partTemplate = sceneManager->getTemplate(path);
        // Skinned meshes bind to the master skeleton's bones by name, while
        // rigid meshes (FO3/FNV mouths, teeth, eyes, hair) hang off the given
        // bone and plain meshes just join the object root.
        if (dynamic_cast<const SceneUtil::Skeleton*>(partTemplate.get()) != nullptr)
            return attachSkinnedPart(partTemplate.get());
        if (rigidParent != nullptr)
            return SceneUtil::attach(partTemplate, mObjectRoot.get(), {}, rigidParent, sceneManager);
        return sceneManager->getInstance(path, mObjectRoot->asGroup());
    }

    osg::ref_ptr<osg::Node> ESM4NpcAnimation::attachSkinnedPart(const osg::Node* partTemplate)
    {
        // FNV part files embed a private skeleton fragment so they can render
        // standalone; instancing them wholesale would add duplicate bone-named
        // chains next to the master skeleton. Keep only the rigs, and hang
        // each one under the master bone named as its skin root — the frame
        // RigGeometry's skin-to-skeleton cancellation expects to find on its
        // parent path.
        Resource::SceneManager* sceneManager = mResourceSystem->getSceneManager();
        osg::ref_ptr<osg::Node> instance = sceneManager->getInstance(partTemplate);
        CollectRigGeometriesVisitor collector;
        instance->accept(collector);
        if (collector.mRigs.empty())
        {
            Log(Debug::Warning) << "No rig geometry in skinned part for " << mPtr.getCellRef().getRefId();
            mObjectRoot->asGroup()->addChild(instance);
            return instance;
        }
        // The holder is never part of the scene: it exists so callers can run
        // their visitors over every attached rig with one accept().
        osg::ref_ptr<osg::Group> holder = new osg::Group;
        const NodeMap& nodeMap = getNodeMap();
        for (const CollectRigGeometriesVisitor::CollectedRig& collected : collector.mRigs)
        {
            // FNV ships two skin conventions: body/armor parts are model-space
            // skins, head parts are root-relative ones (verts and inverse binds
            // in a frame at the head's bind position, recorded as the overall
            // skin transform — translation-only in practice, which keeps the
            // baked verts aligned with the head-local FaceGen morph deltas
            // applied later). The pipeline computes bone matrices against the
            // master skeleton, which pairs only with the model-space kind, so
            // rewrite root-relative skins before binding.
            collected.mRig->normalizeSkinTransform();
            osg::Group* parent = mObjectRoot->asGroup();
            const auto found = nodeMap.find(Misc::StringUtils::lowerCase(collected.mRig->getRootBone()));
            if (found != nodeMap.end())
                parent = found->second;
            // Rebuild the dropped ancestry's state as a chain of plain groups
            // (they carry no transforms, so the skin-to-skeleton frame search
            // still finds the bone on the rig's parent path).
            osg::ref_ptr<osg::Node> nodeToAdd = collected.mRig;
            for (auto it = collected.mInheritedState.rbegin(); it != collected.mInheritedState.rend(); ++it)
            {
                osg::ref_ptr<osg::Group> stateGroup = new osg::Group;
                stateGroup->setStateSet(*it);
                stateGroup->addChild(nodeToAdd);
                nodeToAdd = stateGroup;
            }
            parent->addChild(nodeToAdd);
            collected.mRig->getOrCreateUserDataContainer()->addUserObject(new Resource::TemplateRef(partTemplate));
            holder->addChild(collected.mRig);
        }
        return holder;
    }

    template <class Record>
    static std::string_view chooseTes4EquipmentModel(const Record* rec, bool isFemale)
    {
        if (isFemale && !rec->mModelFemale.empty())
            return rec->mModelFemale.getOriginal();
        else if (!isFemale && !rec->mModelMale.empty())
            return rec->mModelMale.getOriginal();
        else
            return rec->mModel.getOriginal();
    }

    void ESM4NpcAnimation::updatePartsTES4(const ESM4::Npc& traits)
    {
        const ESM4::Race* race = MWClass::ESM4Npc::getRace(mPtr);
        bool isFemale = MWClass::ESM4Npc::isFemale(mPtr);

        // TODO: Body and head parts are placed incorrectly, need to attach to bones

        for (const ESM4::Race::BodyPart& bodyPart : (isFemale ? race->mBodyPartsFemale : race->mBodyPartsMale))
            insertPart(bodyPart.mesh);
        for (const ESM4::Race::BodyPart& bodyPart : race->mHeadParts)
            insertPart(bodyPart.mesh);
        if (!traits.mHair.isZeroOrUnset())
        {
            const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
            if (const ESM4::Hair* hair = store->get<ESM4::Hair>().search(traits.mHair))
                insertPart(hair->mModel.getOriginal());
            else
                Log(Debug::Error) << "Hair not found: " << ESM::RefId(traits.mHair);
        }

        for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(mPtr))
            insertPart(chooseTes4EquipmentModel(armor, isFemale));
        for (const ESM4::Clothing* clothing : MWClass::ESM4Npc::getEquippedClothing(mPtr))
            insertPart(chooseTes4EquipmentModel(clothing, isFemale));
    }

    void ESM4NpcAnimation::updatePartsFONV(const ESM4::Npc& traits)
    {
        const ESM4::Race* race = MWClass::ESM4Npc::getRace(mPtr);
        bool isFemale = MWClass::ESM4Npc::isFemale(mPtr);

        // TODO: Body and head parts are placed incorrectly, need to attach to bones

        // Rigid head part, hair, and head-accessory meshes are modeled in head-local
        // space and expect to be attached to the head bone; skinned ones bind to the
        // skeleton via insertPart. The meshes are authored with world-aligned axes,
        // so cancel out the bind rotation of the bone (Bip01 bones point their X axis
        // along the bone).
        osg::Group* headNode = mObjectRoot->asGroup();
        auto found = getNodeMap().find("Bip01 Head");
        if (found != getNodeMap().end())
        {
            osg::Matrix boneToRoot = osg::Matrix::identity();
            for (osg::Node* node = found->second.get(); node != nullptr && node != mObjectRoot.get();
                node = node->getNumParents() > 0 ? node->getParent(0) : nullptr)
                if (osg::Transform* transform = node->asTransform())
                    if (osg::MatrixTransform* matrixTransform = transform->asMatrixTransform())
                        boneToRoot = boneToRoot * matrixTransform->getMatrix();
            osg::ref_ptr<osg::MatrixTransform> rigidAttach
                = new osg::MatrixTransform(osg::Matrix::rotate(boneToRoot.getRotate().inverse()));
            found->second->addChild(rigidAttach);
            headNode = rigidAttach;
        }
        else
            Log(Debug::Warning) << "Bip01 Head not found in skeleton of " << mPtr.getCellRef().getRefId();

        const bool hasFaceGen = hasNonZero(traits.mSymShapeModeCoefficients)
            || hasNonZero(traits.mAsymShapeModeCoefficients) || hasNonZero(traits.mSymTextureModeCoefficients);

        // Head accessories (hats, glasses, masks) are rigid meshes authored in
        // head-local space: attach them to the head bone and conform them to the
        // FaceGen skull (they ship .egm files like hair does).
        constexpr std::uint32_t headAccessorySlots = ESM4::Armor::FO3_Head | ESM4::Armor::FO3_Hair
            | ESM4::Armor::FO3_Hat | ESM4::Armor::FO3_Headband | ESM4::Armor::FO3_EyeGlasses
            | ESM4::Armor::FO3_NoseRing | ESM4::Armor::FO3_Earrings | ESM4::Armor::FO3_Mask
            | ESM4::Armor::FO3_MouthObject;

        std::uint32_t coveredFlags = 0;
        for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(mPtr))
        {
            coveredFlags |= armor->mArmorFlags;
            const bool headAccessory = (armor->mArmorFlags & headAccessorySlots) != 0
                && (armor->mArmorFlags & ESM4::Armor::FO3_UpperBody) == 0;
            const std::string_view model = chooseTes4EquipmentModel(armor, isFemale);
            osg::ref_ptr<osg::Node> partNode = insertPart(model, headAccessory ? headNode : nullptr);
            if (partNode != nullptr && headAccessory && hasFaceGen)
                applyFaceGenMorphs(partNode, model, traits);
        }

        // FO3/FNV body part slots: 0 = upper body, 1 = left hand, 2 = right hand,
        // 3 = upper body texture (a FaceGen .egt file in the model field, not a mesh)
        const std::vector<ESM4::Race::BodyPart>& bodyParts = isFemale ? race->mBodyPartsFemale : race->mBodyPartsMale;
        for (std::size_t i = 0; i < bodyParts.size() && i < 3; ++i)
        {
            if (i == 0 && (coveredFlags & ESM4::Armor::FO3_UpperBody) != 0)
                continue;
            if (i == 1 && (coveredFlags & ESM4::Armor::FO3_LeftHand) != 0)
                continue;
            if (i == 2 && (coveredFlags & ESM4::Armor::FO3_RightHand) != 0)
                continue;
            insertPart(bodyParts[i].mesh);
        }

        // FO3/FNV head part slots: 0 = head, then ears/mouth/teeth/tongue/eyes.
        // Some races author meshes only for one sex; fall back to the male list.
        const std::vector<ESM4::Race::BodyPart>* headParts = isFemale ? &race->mHeadPartsFemale : &race->mHeadParts;
        if (std::none_of(headParts->begin(), headParts->end(),
                [](const ESM4::Race::BodyPart& part) { return !part.mesh.empty(); }))
            headParts = &race->mHeadParts;
        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();

        // Eye meshes are grayscale; vanilla binds the NPC's eye texture over them.
        VFS::Path::Normalized eyeIcon;
        if (!traits.mEyes.isZeroOrUnset())
        {
            if (const ESM4::Eyes* eyes = store->get<ESM4::Eyes>().search(traits.mEyes))
            {
                if (!eyes->mIcon.empty())
                    eyeIcon = Misc::ResourceHelpers::correctTexturePath(
                        VFS::Path::Normalized(eyes->mIcon), *mResourceSystem->getVFS());
            }
            else
                Log(Debug::Error) << "Eyes not found: " << ESM::RefId(traits.mEyes);
        }

        for (std::size_t i = 0; i < headParts->size(); ++i)
        {
            if (i == 0 && (coveredFlags & ESM4::Armor::FO3_Head) != 0)
                continue;
            osg::ref_ptr<osg::Node> partNode = insertPart((*headParts)[i].mesh, headNode);
            if (partNode == nullptr)
                continue;
            if (hasFaceGen)
                applyFaceGenMorphs(partNode, (*headParts)[i].mesh, traits);
            // Slots 6 and 7 are the left and right eye.
            if ((i == 6 || i == 7) && !eyeIcon.value().empty())
            {
                ReplacePartTexturesVisitor replaceTextures(*mResourceSystem, eyeIcon);
                partNode->accept(replaceTextures);
                replaceTextures.finish();
            }
        }

        const osg::Vec3f hairColour(
            traits.mHairColour.red / 255.f, traits.mHairColour.green / 255.f, traits.mHairColour.blue / 255.f);

        // FNV NPCs carry personal head parts on top of the race's: facial hair and
        // eyebrows, which attach to the head and tint with the hair colour.
        if ((coveredFlags & ESM4::Armor::FO3_Head) == 0)
        {
            for (ESM::FormId partId : traits.mHeadParts)
            {
                if (partId.isZeroOrUnset())
                    continue;
                const ESM4::HeadPart* part = store->get<ESM4::HeadPart>().search(partId);
                if (part == nullptr)
                {
                    Log(Debug::Error) << "Head part not found: " << ESM::RefId(partId);
                    continue;
                }
                if (osg::ref_ptr<osg::Node> partNode = insertPart(part->mModel.getOriginal(), headNode))
                {
                    if (hasFaceGen)
                        applyFaceGenMorphs(partNode, part->mModel.getOriginal(), traits);
                    TintVertexColoursVisitor tint(hairColour);
                    partNode->accept(tint);
                    tint.finish();
                }
            }
        }

        // Hats occupy the hair slot in FO3/FNV, which is why equipping one removes hair.
        if (!traits.mHair.isZeroOrUnset() && (coveredFlags & (ESM4::Armor::FO3_Hair | ESM4::Armor::FO3_Hat)) == 0)
        {
            if (const ESM4::Hair* hair = store->get<ESM4::Hair>().search(traits.mHair))
            {
                // Hair meshes carry both a "NoHat" and a "Hat" variant; without headgear
                // only the former should be visible.
                if (osg::ref_ptr<osg::Node> hairNode = insertPart(hair->mModel.getOriginal(), headNode))
                {
                    SceneUtil::FindByNameVisitor findHat("Hat");
                    hairNode->accept(findHat);
                    if (findHat.mFoundNode != nullptr)
                        findHat.mFoundNode->setNodeMask(0);

                    // Hair ships .egm files too, so it conforms to the morphed skull.
                    if (hasFaceGen)
                        applyFaceGenMorphs(hairNode, hair->mModel.getOriginal(), traits);

                    if (!hair->mIcon.empty())
                    {
                        const VFS::Path::Normalized icon = Misc::ResourceHelpers::correctTexturePath(
                            VFS::Path::Normalized(hair->mIcon), *mResourceSystem->getVFS());
                        ReplacePartTexturesVisitor replaceTextures(*mResourceSystem, icon);
                        hairNode->accept(replaceTextures);
                        replaceTextures.finish();
                    }

                    // Hair meshes are grayscale and meant to be tinted with the NPC's hair colour.
                    TintVertexColoursVisitor tint(hairColour);
                    hairNode->accept(tint);
                    tint.finish();
                }
            }
            else
                Log(Debug::Error) << "Hair not found: " << ESM::RefId(traits.mHair);
        }
    }

    void ESM4NpcAnimation::insertHeadParts(
        const std::vector<ESM::FormId>& partIds, std::set<uint32_t>& usedHeadPartTypes)
    {
        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();
        for (ESM::FormId partId : partIds)
        {
            if (partId.isZeroOrUnset())
                continue;
            const ESM4::HeadPart* part = store->get<ESM4::HeadPart>().search(partId);
            if (!part)
            {
                Log(Debug::Error) << "Head part not found: " << ESM::RefId(partId);
                continue;
            }
            if (usedHeadPartTypes.emplace(part->mType).second)
                insertPart(part->mModel.getOriginal());
        }
    }

    void ESM4NpcAnimation::updatePartsTES5(const ESM4::Npc& traits)
    {
        const MWWorld::ESMStore* store = MWBase::Environment::get().getESMStore();

        const ESM4::Race* race = MWClass::ESM4Npc::getRace(mPtr);
        bool isFemale = MWClass::ESM4Npc::isFemale(mPtr);

        std::vector<const ESM4::ArmorAddon*> armorAddons;

        auto findArmorAddons = [&](const ESM4::Armor* armor) {
            for (ESM::FormId armaId : armor->mAddOns)
            {
                if (armaId.isZeroOrUnset())
                    continue;
                const ESM4::ArmorAddon* arma = store->get<ESM4::ArmorAddon>().search(armaId);
                if (!arma)
                {
                    Log(Debug::Error) << "ArmorAddon not found: " << ESM::RefId(armaId);
                    continue;
                }
                bool compatibleRace = arma->mRacePrimary == traits.mRace;
                for (auto r : arma->mRaces)
                    if (r == traits.mRace)
                        compatibleRace = true;
                if (compatibleRace)
                    armorAddons.push_back(arma);
            }
        };

        for (const ESM4::Armor* armor : MWClass::ESM4Npc::getEquippedArmor(mPtr))
            findArmorAddons(armor);
        if (!traits.mWornArmor.isZeroOrUnset())
        {
            if (const ESM4::Armor* armor = store->get<ESM4::Armor>().search(traits.mWornArmor))
                findArmorAddons(armor);
            else
                Log(Debug::Error) << "Worn armor not found: " << ESM::RefId(traits.mWornArmor);
        }
        if (!race->mSkin.isZeroOrUnset())
        {
            if (const ESM4::Armor* armor = store->get<ESM4::Armor>().search(race->mSkin))
                findArmorAddons(armor);
            else
                Log(Debug::Error) << "Skin not found: " << ESM::RefId(race->mSkin);
        }

        if (isFemale)
            std::sort(armorAddons.begin(), armorAddons.end(),
                [](auto x, auto y) { return x->mFemalePriority > y->mFemalePriority; });
        else
            std::sort(armorAddons.begin(), armorAddons.end(),
                [](auto x, auto y) { return x->mMalePriority > y->mMalePriority; });

        uint32_t usedParts = 0;
        for (const ESM4::ArmorAddon* arma : armorAddons)
        {
            const uint32_t covers = arma->mBodyTemplate.bodyPart;
            // if body is already covered, skip to avoid clipping
            if (covers & usedParts & ESM4::Armor::TES5_Body)
                continue;
            // if covers at least something that wasn't covered before - add model
            if (covers & ~usedParts)
            {
                usedParts |= covers;
                insertPart(isFemale ? arma->mModelFemale.getOriginal() : arma->mModelMale.getOriginal());
            }
        }

        std::set<uint32_t> usedHeadPartTypes;
        if (usedParts & ESM4::Armor::TES5_Hair)
            usedHeadPartTypes.insert(ESM4::HeadPart::Type_Hair);
        insertHeadParts(traits.mHeadParts, usedHeadPartTypes);
        insertHeadParts(isFemale ? race->mHeadPartIdsFemale : race->mHeadPartIdsMale, usedHeadPartTypes);
    }
}
