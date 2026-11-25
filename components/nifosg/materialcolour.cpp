#include "materialcolour.hpp"

#include <string>

#include <osg/Group>
#include <osg/Material>
#include <osg/NodeVisitor>
#include <osg/StateSet>
#include <osg/Uniform>
#include <osg/ValueObject>

namespace NifOsg
{
    namespace
    {
        class NoLightingMaterialColourVisitor : public osg::NodeVisitor
        {
        public:
            NoLightingMaterialColourVisitor()
                : osg::NodeVisitor(TRAVERSE_ALL_CHILDREN)
            {
            }

            void apply(osg::Node& node) override
            {
                applyTo(node);
                traverse(node);
            }

            unsigned int mApplied = 0;

        private:
            void applyTo(osg::Node& node)
            {
                // The loader leaves a shape's properties on its node. Its drawable is shared between the
                // instances of the model, and is not to be given anything.
                if (node.asDrawable() != nullptr)
                    return;
                const osg::StateSet* stateset = node.getStateSet();
                if (stateset == nullptr)
                    return;
                std::string shader;
                if (!node.getUserValue("shaderPrefix", shader) || shader != "bs/nolighting")
                    return;
                const auto* material
                    = static_cast<const osg::Material*>(stateset->getAttribute(osg::StateAttribute::MATERIAL));
                if (material == nullptr)
                    return;
                const osg::Vec4f& emission = material->getEmission(osg::Material::FRONT);
                osg::Vec3f colour(emission.x(), emission.y(), emission.z());
                if (colour == osg::Vec3f())
                    return;
                float multiple = 1.f;
                if (const osg::Uniform* uniform = stateset->getUniform("emissiveMult"))
                    uniform->get(multiple);
                colour *= multiple;

                osg::ref_ptr<osg::StateSet> own = new osg::StateSet(*stateset, osg::CopyOp::SHALLOW_COPY);
                own->removeUniform("selfIllumination");
                own->addUniform(new osg::Uniform("selfIllumination", colour));
                node.setStateSet(own);
                ++mApplied;
            }
        };
    }

    unsigned int applyNoLightingMaterialColour(osg::Node& root)
    {
        NoLightingMaterialColourVisitor visitor;
        root.accept(visitor);
        return visitor.mApplied;
    }
}
