#include "facegenfilemanager.hpp"

#include <osg/Object>

#include <components/debug/debuglog.hpp>
#include <components/facegen/egmfile.hpp>
#include <components/facegen/egtfile.hpp>
#include <components/files/istreamptr.hpp>
#include <components/vfs/manager.hpp>

#include "objectcache.hpp"

namespace Resource
{
    namespace
    {
        template <class File>
        class FaceGenFileHolder : public osg::Object
        {
        public:
            FaceGenFileHolder(std::shared_ptr<const File> file)
                : mFile(std::move(file))
            {
            }
            FaceGenFileHolder(const FaceGenFileHolder& copy, const osg::CopyOp& copyop)
                : mFile(copy.mFile)
            {
            }
            FaceGenFileHolder() = default;

            osg::Object* cloneType() const override { return new FaceGenFileHolder; }
            osg::Object* clone(const osg::CopyOp& copyop) const override
            {
                return new FaceGenFileHolder(*this, copyop);
            }
            const char* libraryName() const override { return "Resource"; }
            const char* className() const override { return "FaceGenFileHolder"; }

            std::shared_ptr<const File> mFile;
        };

        template <class File>
        std::shared_ptr<const File> loadFaceGenFile(
            GenericObjectCache<std::string>& cache, const VFS::Manager& vfs, VFS::Path::NormalizedView name)
        {
            osg::ref_ptr<osg::Object> obj = cache.getRefFromObjectCache(name);
            if (obj != nullptr)
                return static_cast<FaceGenFileHolder<File>*>(obj.get())->mFile;

            std::shared_ptr<const File> file;
            if (Files::IStreamPtr stream = vfs.find(name))
            {
                try
                {
                    file = std::make_shared<File>(*stream);
                }
                catch (const std::exception& e)
                {
                    Log(Debug::Error) << "Failed to load FaceGen file " << name << ": " << e.what();
                }
            }
            cache.addEntryToObjectCache(name.value(), new FaceGenFileHolder<File>(file));
            return file;
        }
    }

    FaceGenFileManager::FaceGenFileManager(const VFS::Manager* vfs, double expiryDelay)
        : ResourceManager(vfs, expiryDelay)
    {
    }

    FaceGenFileManager::~FaceGenFileManager() = default;

    std::shared_ptr<const FaceGen::EgmFile> FaceGenFileManager::getEgm(VFS::Path::NormalizedView name)
    {
        return loadFaceGenFile<FaceGen::EgmFile>(*mCache, *mVFS, name);
    }

    std::shared_ptr<const FaceGen::EgtFile> FaceGenFileManager::getEgt(VFS::Path::NormalizedView name)
    {
        return loadFaceGenFile<FaceGen::EgtFile>(*mCache, *mVFS, name);
    }

    void FaceGenFileManager::reportStats(unsigned int frameNumber, osg::Stats* stats) const
    {
        Resource::reportStats("FaceGen", frameNumber, mCache->getStats(), *stats);
    }
}
