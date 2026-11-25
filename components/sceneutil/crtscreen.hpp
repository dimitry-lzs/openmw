#ifndef OPENMW_COMPONENTS_SCENEUTIL_CRTSCREEN_H
#define OPENMW_COMPONENTS_SCENEUTIL_CRTSCREEN_H

#include <string>
#include <string_view>
#include <vector>

namespace osg
{
    class Node;
}

namespace SceneUtil
{
    /// Whether a model is one whose screens are to be drawn as cathode ray tubes: one whose path starts with
    /// an entry of the list (the "crt screens" setting). An entry may be written with either slash and in any
    /// case; an empty one matches nothing.
    /// @param model A normalized path.
    bool isCrtScreenModel(std::string_view model, const std::vector<std::string>& prefixes);

    /// Marks a shape as the face of a cathode ray tube: the no-lighting shader then draws the tube's raster
    /// lines, its glowing line and its darker rim over what the shape shows (lib/crt/screen.glsl). A shape
    /// that blends is taken for a layer over the picture (the static of a securitron), any other for the
    /// picture itself.
    ///
    /// The mark is a shader define on a copy of the state set that only this shape holds, so call it on an
    /// instance, never on a template.
    void setCrtScreen(osg::Node& shape);
}

#endif
