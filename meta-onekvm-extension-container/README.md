# OpenEmbedded layer

This layer packages the container extension and its NanoKVM `.ipks` bundle.
The integrating distro must set `ONEKVM_COMPONENT_SRCREV`. The layer supports
`wrynose` and depends on the distro-owned `onekvm` layer.
