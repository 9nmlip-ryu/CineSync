set(browser_files)
foreach(file background.js bookmark.js content.js watch.js loading.js logo.svg local-update.js manifest.json panel.js
             popup.html popup.js sampler.js server.js video-id.js icon16.png icon32.png icon48.png icon128.png)
    set_source_files_properties("../extension/${file}" PROPERTIES QT_RESOURCE_ALIAS "${file}")
    list(APPEND browser_files "../extension/${file}")
endforeach()
qt_add_resources(cinesyncObjects browser PREFIX "/browser" FILES ${browser_files})
