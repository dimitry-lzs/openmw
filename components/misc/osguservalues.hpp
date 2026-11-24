#ifndef OPENMW_COMPONENTS_MISC_OSGUSERVALUES_H
#define OPENMW_COMPONENTS_MISC_OSGUSERVALUES_H

#include <string>

namespace Misc
{
    struct OsgUserValues
    {
        static const std::string sFileHash;
        static const std::string sXSoftEffect;
        /// On the root of a scene loaded from a NIF: the bone of the actor's skeleton the file says it hangs
        /// from (the "Prn" string of the file's root node, on the rigid parts of FO3/FNV creatures).
        static const std::string sParentBone;
        /// Beside sParentBone, when it is not identity: the transform of the file's root node against that bone
        /// (an osg::Matrixf). The loader leaves it out of the scene, as it does for every file's root.
        static const std::string sParentBoneTransform;
    };
}

#endif
