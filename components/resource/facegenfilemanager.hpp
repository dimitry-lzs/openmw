#ifndef OPENMW_COMPONENTS_RESOURCE_FACEGENFILEMANAGER_HPP
#define OPENMW_COMPONENTS_RESOURCE_FACEGENFILEMANAGER_HPP

#include <memory>

#include <components/vfs/pathutil.hpp>

#include "resourcemanager.hpp"

namespace FaceGen
{
    class EgmFile;
    class EgtFile;
}

namespace Resource
{
    /// @brief Caches parsed FaceGen basis files (.egm). Absence and parse
    /// failures are cached too, so callers may probe candidate paths cheaply.
    /// @note May be used from any thread.
    class FaceGenFileManager : public ResourceManager
    {
    public:
        explicit FaceGenFileManager(const VFS::Manager* vfs, double expiryDelay);
        ~FaceGenFileManager();

        /// Returns nullptr if the file is missing from the VFS or fails to parse (logged once).
        std::shared_ptr<const FaceGen::EgmFile> getEgm(VFS::Path::NormalizedView name);

        /// Returns nullptr if the file is missing from the VFS or fails to parse (logged once).
        std::shared_ptr<const FaceGen::EgtFile> getEgt(VFS::Path::NormalizedView name);

        void reportStats(unsigned int frameNumber, osg::Stats* stats) const override;
    };
}

#endif
