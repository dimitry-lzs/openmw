#ifndef OPENMW_COMPONENTS_NIFOSG_MATERIALCOLOUR_H
#define OPENMW_COMPONENTS_NIFOSG_MATERIALCOLOUR_H

namespace osg
{
    class Node;
}

namespace NifOsg
{
    /// Gives every shape under the root that Fallout 3 and New Vegas draw without lighting the colour the game
    /// multiplies its texture by, where its material states one.
    ///
    /// Each of the game's no-lighting pixel shaders multiplies the texture by a constant its table calls
    /// MaterialColor (NOLIGHTTEX.pso and its siblings in shaderpackageNNN.sdp). A securitron's face follows the
    /// material's emissive colour times its emissive multiple through that constant, and the static over the
    /// face is as faint as its own (0.098 times 3) says. A black emissive is left alone: it is what a material
    /// holds that nobody set, 2,875 of the game's 6,305 no-lighting shapes have one, and fake skies and flames
    /// are among them.
    ///
    /// The colour goes into the uniform a sequence's SELF_ILLUM track animates (NifOsg::SelfIlluminationController),
    /// on a copy of the state set that only this shape holds, so call it on an instance, never on a template.
    ///
    /// @return How many shapes were given a colour.
    unsigned int applyNoLightingMaterialColour(osg::Node& root);
}

#endif
