#include "crtscreen.hpp"

#include <algorithm>

#include <osg/Node>
#include <osg/StateSet>

#include <components/misc/strings/algorithm.hpp>
#include <components/vfs/pathutil.hpp>

namespace SceneUtil
{
    bool isCrtScreenModel(std::string_view model, const std::vector<std::string>& prefixes)
    {
        return std::any_of(prefixes.begin(), prefixes.end(), [&](const std::string& entry) {
            std::string prefix = entry;
            Misc::StringUtils::trim(prefix);
            if (prefix.empty())
                return false;
            VFS::Path::normalizeFilenameInPlace(prefix);
            return model.starts_with(prefix);
        });
    }

    void setCrtScreen(osg::Node& shape)
    {
        const osg::StateSet* shared = shape.getStateSet();
        osg::ref_ptr<osg::StateSet> own
            = shared == nullptr ? new osg::StateSet : new osg::StateSet(*shared, osg::CopyOp::SHALLOW_COPY);
        const bool blended = (own->getMode(GL_BLEND) & osg::StateAttribute::ON) != 0;
        own->setDefine("CRT_SCREEN", blended ? "2" : "1", osg::StateAttribute::ON);
        shape.setStateSet(own);
    }
}
