#!/usr/bin/env python3
"""\
@file viewer_manifest.py
@author Ryan Williams
@brief Description of all installer viewer files, and methods for packaging
       them into installers for all supported platforms.

$LicenseInfo:firstyear=2006&license=viewerlgpl$
Second Life Viewer Source Code
Copyright (C) 2006-2014, Linden Research, Inc.

This library is free software; you can redistribute it and/or
modify it under the terms of the GNU Lesser General Public
License as published by the Free Software Foundation;
version 2.1 of the License only.

This library is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public
License along with this library; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA

Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
$/LicenseInfo$
"""
import errno
import glob
import itertools
import json
import os
import os.path
import plistlib
import random
import re
import secrets
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time

viewer_dir = os.path.dirname(__file__)
# Add indra/lib/python to our path so we don't have to muck with PYTHONPATH.
# Put it FIRST because some of our build hosts have an ancient install of
# indra.util.llmanifest under their system Python!
sys.path.insert(0, os.path.join(viewer_dir, os.pardir, "lib", "python"))
from indra.util.llmanifest import LLManifest, main, path_ancestors, CHANNEL_VENDOR_BASE, RELEASE_CHANNEL, ManifestError, MissingError
import llsd

class ViewerManifest(LLManifest):
    def is_packaging_viewer(self):
        # Some commands, files will only be included
        # if we are packaging the viewer on windows.
        # This manifest is also used to copy
        # files during the build (see copy_w_viewer_manifest
        # and copy_l_viewer_manifest targets)
        return 'package' in self.args['actions']

    def construct(self):
        super(ViewerManifest, self).construct()
        self.path(src="../../scripts/messages/message_template.msg", dst="app_settings/message_template.msg")

        # ... and the lsl/lua script definition files (needed at build time and packaging)
        pkgdir = os.path.join(self.args['build'], os.pardir, 'packages')
        with self.prefix(src=os.path.join(pkgdir, 'lsl_definitions'), dst="app_settings/syntax_default"):
            self.path("*.txt")
            self.path("*.yaml")
            self.path("*.xml")
            self.path("*.json")
            self.path("*.luau")
            self.path("*.yml")

        if self.is_packaging_viewer():
            with self.prefix(src_dst="app_settings"):
                self.exclude("logcontrol.xml")
                self.exclude("logcontrol-dev.xml")
                self.path("*.ini")
                self.path("*.txt")
                self.path("*.xml")

                # include the entire shaders directory recursively
                self.path("shaders")
                # include the extracted list of contributors
                contributions_path = os.path.join(self.args['source'], "..", "..", "doc", "contributions.txt")
                contributor_names = self.extract_names(contributions_path)
                self.put_in_file(contributor_names.encode(), "contributors.txt", src=contributions_path)

                # ... and the default camera position settings
                self.path("camera")

                # ... and the entire windlight directory
                self.path("windlight")

                # ... and the entire image filters directory
                self.path("filters")

                # ... and the included spell checking dictionaries
                pkgdir = os.path.join(self.args['build'], os.pardir, 'packages')
                with self.prefix(src=pkgdir):
                    self.path("dictionaries")

                # include the extracted packages information
                self.path(src=os.path.join(self.args['build'],"packages-info.txt"), dst="packages-info.txt")
                # CHOP-955: If we have "sourceid" or "viewer_channel" in the
                # build process environment, generate it into
                # settings_install.xml.
                settings_template = dict(
                    sourceid=dict(Comment='Identify referring agency to Linden web servers',
                                  Persist=1,
                                  Type='String',
                                  Value=''),
                    CmdLineGridChoice=dict(Comment='Default grid',
                                  Persist=0,
                                  Type='String',
                                  Value=''),
                    CmdLineChannel=dict(Comment='Command line specified channel name',
                                        Persist=0,
                                        Type='String',
                                        Value=''))
                settings_install = {}
                sourceid = self.args.get('sourceid')
                if sourceid:
                    settings_install['sourceid'] = settings_template['sourceid'].copy()
                    settings_install['sourceid']['Value'] = sourceid
                    print("Set sourceid in settings_install.xml to '%s'" % sourceid)

                if self.args.get('channel_suffix'):
                    settings_install['CmdLineChannel'] = settings_template['CmdLineChannel'].copy()
                    settings_install['CmdLineChannel']['Value'] = self.channel_with_pkg_suffix()
                    print("Set CmdLineChannel in settings_install.xml to '%s'" % self.channel_with_pkg_suffix())

                if self.args.get('grid'):
                    settings_install['CmdLineGridChoice'] = settings_template['CmdLineGridChoice'].copy()
                    settings_install['CmdLineGridChoice']['Value'] = self.grid()
                    print("Set CmdLineGridChoice in settings_install.xml to '%s'" % self.grid())

                # put_in_file(src=) need not be an actual pathname; it
                # only needs to be non-empty
                self.put_in_file(llsd.format_pretty_xml(settings_install),
                                 "settings_install.xml",
                                 src="environment")

            # Include the full Luau license in the packaged viewer.
            with self.prefix(src=pkgdir):
                self.path("LICENSES/luau.txt")

            with self.prefix(src_dst="character"):
                self.path("*.llm")
                self.path("*.xml")
                self.path("*.tga")

            # Include our fonts
            with self.prefix(src="../packages/fonts",src_dst="fonts"):
                self.path("*.ttf")
                self.path("*.txt")

            # skins
            with self.prefix(src_dst="skins"):
                    # include the entire textures directory recursively
                    with self.prefix(src_dst="*/textures"):
                            self.path("*/*.jpg")
                            self.path("*/*.png")
                            self.path("*.tga")
                            self.path("*.j2c")
                            self.path("*.png")
                            self.path("textures.xml")
                    self.path("*/xui/*/*.xml")
                    self.path("*/xui/*/widgets/*.xml")
                    self.path("*/*.xml")

                    # Update: 2017-11-01 CP Now we store app code in the html folder
                    #         Initially the HTML/JS code to render equirectangular
                    #         images for the 360 capture feature but more to follow.
                    with self.prefix(src="*/html", dst="*/html"):
                        self.path("*/*/*/*.js")
                        self.path("*/*/*.html")

            #build_data.json.  Standard with exception handling is fine.  If we can't open a new file for writing, we have worse problems
            #platform is computed above with other arg parsing
            build_data_dict = {"Type":"viewer","Version":'.'.join(self.args['version']),
                            "Channel Base": CHANNEL_VENDOR_BASE,
                            "Channel":self.channel_with_pkg_suffix(),
                            "Platform":self.build_data_json_platform,
                            "Address Size":self.address_size,
                            "Update Service":"https://update.secondlife.com/update",
                            }
            # Only store this if it's both present and non-empty
            bugsplat_db = self.args.get('bugsplat')
            if bugsplat_db:
                build_data_dict["BugSplat DB"] = bugsplat_db
            build_data_dict = self.finish_build_data_dict(build_data_dict)
            with open(os.path.join(os.pardir,'build_data.json'), 'w') as build_data_handle:
                json.dump(build_data_dict,build_data_handle)

            #we likely no longer need the test, since we will throw an exception above, but belt and suspenders and we get the
            #return code for free.
            if not self.path2basename(os.pardir, "build_data.json"):
                print("No build_data.json file")

    def finish_build_data_dict(self, build_data_dict):
        return build_data_dict

    def grid(self):
        return self.args['grid']

    def channel(self):
        return self.args['channel']

    def channel_with_pkg_suffix(self):
        fullchannel=self.channel()
        channel_suffix = self.args.get('channel_suffix')
        if channel_suffix:
            fullchannel+=' '+channel_suffix
        return fullchannel

    def channel_variant(self):
        global CHANNEL_VENDOR_BASE
        return self.channel().replace(CHANNEL_VENDOR_BASE, "").strip()

    def channel_type(self): # returns 'release', 'beta', 'project', or 'test'
        channel_qualifier=self.channel_variant().lower()
        if channel_qualifier.startswith('release'):
            channel_type='release'
        elif channel_qualifier.startswith('beta'):
            channel_type='beta'
        elif channel_qualifier.startswith('project'):
            channel_type='project'
        else:
            channel_type='test'
        return channel_type

    def channel_variant_app_suffix(self):
        # get any part of the channel name after the CHANNEL_VENDOR_BASE
        suffix=self.channel_variant()
        # by ancient convention, we don't use Release in the app name
        if self.channel_type() == 'release':
            suffix=suffix.replace('Release', '').strip()
        # for the base release viewer, suffix will now be null - for any other, append what remains
        if suffix:
            suffix = "_".join([''] + suffix.split())
        # the additional_packages mechanism adds more to the installer name (but not to the app name itself)
        # ''.split() produces empty list, so suffix only changes if
        # channel_suffix is non-empty
        suffix = "_".join([suffix] + self.args.get('channel_suffix', '').split())
        return suffix

    def installer_base_name(self):
        global CHANNEL_VENDOR_BASE
        # a standard map of strings for replacing in the templates
        substitution_strings = {
            'channel_vendor_base' : '_'.join(CHANNEL_VENDOR_BASE.split()),
            'channel_variant_underscores':self.channel_variant_app_suffix(),
            'version_underscores' : '_'.join(self.args['version']),
            'arch':self.args['arch']
            }
        return "%(channel_vendor_base)s%(channel_variant_underscores)s_%(version_underscores)s_%(arch)s" % substitution_strings

    def installer_base_name_mac(self):
        global CHANNEL_VENDOR_BASE
        # a standard map of strings for replacing in the templates
        substitution_strings = {
            'channel_vendor_base' : '_'.join(CHANNEL_VENDOR_BASE.split()),
            'channel_variant_underscores':self.channel_variant_app_suffix(),
            'version_underscores' : '_'.join(self.args['version'])
            }
        return "%(channel_vendor_base)s%(channel_variant_underscores)s_%(version_underscores)s_universal" % substitution_strings

    def app_name(self):
        global CHANNEL_VENDOR_BASE
        channel_type=self.channel_type()
        if channel_type == 'release':
            app_suffix='Viewer'
        else:
            app_suffix=self.channel_variant()
        return CHANNEL_VENDOR_BASE + ' ' + app_suffix

    def exec_name(self):
        return "SecondLifeViewer"

    def app_name_oneword(self):
        return ''.join(self.app_name().split())

    def icon_path(self):
        return "icons/" + self.channel_type()

    def extract_names(self,src):
        """Extract contributor names from source file, returns string"""
        try:
            with open(src, 'r') as contrib_file:
                lines = contrib_file.readlines()
        except IOError:
            print("Failed to open '%s'" % src)
            raise

        # All lines up to and including the first blank line are the file header; skip them
        lines.reverse() # so that pop will pull from first to last line
        while not re.match(r"\s*$", lines.pop()) :
            pass # do nothing

        # A line that starts with a non-whitespace character is a name; all others describe contributions, so collect the names
        names = []
        for line in lines :
            if re.match(r"\S", line) :
                names.append(line.rstrip())
        # It's not fair to always put the same people at the head of the list
        random.shuffle(names)
        return ', '.join(names)

    def relsymlinkf(self, src, dst=None, catch=True):
        """
        relsymlinkf() is just like symlinkf(), but instead of requiring the
        caller to pass 'src' as a relative pathname, this method expects 'src'
        to be absolute, and creates a symlink whose target is the relative
        path from 'src' to dirname(dst).
        """
        dstdir, dst = self._symlinkf_prep_dst(src, dst)

        # Determine the relative path starting from the directory containing
        # dst to the intended src.
        src = self.relpath(src, dstdir)

        self._symlinkf(src, dst, catch)
        return dst

    def symlinkf(self, src, dst=None, catch=True):
        """
        Like ln -sf, but uses os.symlink() instead of running ln. This creates
        a symlink at 'dst' that points to 'src' -- see:
        https://docs.python.org/3/library/os.html#os.symlink

        If you omit 'dst', this creates a symlink with basename(src) at
        get_dst_prefix() -- in other words: put a symlink to this pathname
        here at the current dst prefix.

        'src' must specifically be a *relative* symlink. It makes no sense to
        create an absolute symlink pointing to some path on the build machine!

        Also:
        - We prepend 'dst' with the current get_dst_prefix(), so it has similar
          meaning to associated self.path() calls.
        - We ensure that the containing directory os.path.dirname(dst) exists
          before attempting the symlink.

        If you pass catch=False, exceptions will be propagated instead of
        caught.
        """
        dstdir, dst = self._symlinkf_prep_dst(src, dst)
        self._symlinkf(src, dst, catch)
        return dst

    def _symlinkf_prep_dst(self, src, dst):
        # helper for relsymlinkf() and symlinkf()
        if dst is None:
            dst = os.path.basename(src)
        dst = os.path.join(self.get_dst_prefix(), dst)
        # Seems silly to prepend get_dst_prefix() to dst only to call
        # os.path.dirname() on it again, but this works even when the passed
        # 'dst' is itself a pathname.
        dstdir = os.path.dirname(dst)
        self.cmakedirs(dstdir)
        return (dstdir, dst)

    def _symlinkf(self, src, dst, catch):
        # helper for relsymlinkf() and symlinkf()
        # the passed src must be relative
        if os.path.isabs(src):
            raise ManifestError("Do not symlinkf(absolute %r, asis=True)" % src)

        # The outer catch is the one that reports failure even after attempted
        # recovery.
        try:
            # At the inner layer, recovery may be possible.
            try:
                os.symlink(src, dst)
            except OSError as err:
                if err.errno != errno.EEXIST:
                    raise
                # We could just blithely attempt to remove and recreate the target
                # file, but that strategy doesn't work so well if we don't have
                # permissions to remove it. Check to see if it's already the
                # symlink we want, which is the usual reason for EEXIST.
                elif os.path.islink(dst):
                    if os.readlink(dst) == src:
                        # the requested link already exists
                        pass
                    else:
                        # dst is the wrong symlink; attempt to remove and recreate it
                        os.remove(dst)
                        os.symlink(src, dst)
                elif os.path.isdir(dst):
                    print("Requested symlink (%s) exists but is a directory; replacing" % dst)
                    shutil.rmtree(dst)
                    os.symlink(src, dst)
                elif os.path.exists(dst):
                    print("Requested symlink (%s) exists but is a file; replacing" % dst)
                    os.remove(dst)
                    os.symlink(src, dst)
                else:
                    # out of ideas
                    raise
        except Exception as err:
            # report
            print("Can't symlink %r -> %r: %s: %s" % \
                  (dst, src, err.__class__.__name__, err))
            # if caller asked us not to catch, re-raise this exception
            if not catch:
                raise

    def relpath(self, path, base=None, symlink=False):
        """
        Return the relative path from 'base' to the passed 'path'. If base is
        omitted, self.get_dst_prefix() is assumed. In other words: make a
        same-name symlink to this path right here in the current dest prefix.

        Normally we resolve symlinks. To retain symlinks, pass symlink=True.
        """
        if base is None:
            base = self.get_dst_prefix()

        # Since we use os.path.relpath() for this, which is purely textual, we
        # must ensure that both pathnames are absolute.
        if symlink:
            # symlink=True means: we know path is (or indirects through) a
            # symlink, don't resolve, we want to use the symlink.
            abspath = os.path.abspath
        else:
            # symlink=False means to resolve any symlinks we may find
            abspath = os.path.realpath

        return os.path.relpath(abspath(path), abspath(base))

    def set_github_output_path(self, variable, path):
        self.set_github_output(variable,
                               os.path.normpath(os.path.join(self.get_dst_prefix(), path)))

    def set_github_output(self, variable, *values):
        GITHUB_OUTPUT = os.getenv('GITHUB_OUTPUT')
        if GITHUB_OUTPUT and values:
            with open(GITHUB_OUTPUT, 'a') as outf:
                if len(values) == 1:
                    print('='.join((variable, values[0])), file=outf)
                else:
                    delim = secrets.token_hex(8)
                    print('<<'.join((variable, delim)), file=outf)
                    for value in values:
                        print(value, file=outf)
                    print(delim, file=outf)


class Windows_x86_64_Manifest(ViewerManifest):
    # We want the platform, per se, for every Windows build to be 'win'. The
    # VMP will concatenate that with the address_size.
    build_data_json_platform = 'win'
    address_size = 64

    def final_exe(self):
        return self.exec_name()+".exe"

    def finish_build_data_dict(self, build_data_dict):
        build_data_dict['Executable'] = self.final_exe()
        build_data_dict['AppName']    = self.app_name()
        return build_data_dict

    def test_msvcrt_and_copy_action(self, src, dst):
        # This is used to test a dll manifest.
        # It is used as a temporary override during the construct method
        from test_win32_manifest import test_assembly_binding
        # TODO: This is redundant with LLManifest.copy_action(). Why aren't we
        # calling copy_action() in conjunction with test_assembly_binding()?
        if src and (os.path.exists(src) or os.path.islink(src)):
            # ensure that destination path exists
            self.cmakedirs(os.path.dirname(dst))
            self.created_paths.append(dst)
            if not os.path.isdir(src):
                if(self.args['buildtype'].lower() == 'debug'):
                    test_assembly_binding(src, "Microsoft.VC80.DebugCRT", "8.0.50727.4053")
                else:
                    test_assembly_binding(src, "Microsoft.VC80.CRT", "8.0.50727.4053")
                self.ccopy(src,dst)
            else:
                raise Exception("Directories are not supported by test_CRT_and_copy_action()")
        else:
            print("Doesn't exist:", src)

    def test_for_no_msvcrt_manifest_and_copy_action(self, src, dst):
        # This is used to test that no manifest for the msvcrt exists.
        # It is used as a temporary override during the construct method
        from test_win32_manifest import test_assembly_binding
        from test_win32_manifest import NoManifestException, NoMatchingAssemblyException
        # TODO: This is redundant with LLManifest.copy_action(). Why aren't we
        # calling copy_action() in conjunction with test_assembly_binding()?
        if src and (os.path.exists(src) or os.path.islink(src)):
            # ensure that destination path exists
            self.cmakedirs(os.path.dirname(dst))
            self.created_paths.append(dst)
            if not os.path.isdir(src):
                try:
                    if(self.args['buildtype'].lower() == 'debug'):
                        test_assembly_binding(src, "Microsoft.VC80.DebugCRT", "")
                    else:
                        test_assembly_binding(src, "Microsoft.VC80.CRT", "")
                    raise Exception("Unknown condition")
                except NoManifestException as err:
                    pass
                except NoMatchingAssemblyException as err:
                    pass

                self.ccopy(src,dst)
            else:
                raise Exception("Directories are not supported by test_CRT_and_copy_action()")
        else:
            print("Doesn't exist:", src)

    def construct(self):
        super().construct()

        pkgdir = os.path.join(self.args['build'], os.pardir, 'packages')
        relpkgdir = os.path.join(pkgdir, "lib", "release")
        debpkgdir = os.path.join(pkgdir, "lib", "debug")

        if self.is_packaging_viewer():
            # Find secondlife-bin.exe in the 'configuration' dir, then rename it to the result of final_exe.
            self.path(src='%s/secondlife-bin.exe' % self.args['configuration'], dst=self.final_exe())

            GITHUB_OUTPUT = os.getenv('GITHUB_OUTPUT')
            if GITHUB_OUTPUT:
                # Emit the whole app image as one of the GitHub step outputs. We
                # want the whole app -- but NOT the extraneous build products that
                # get tossed into the same directory, such as the installer and
                # the symbols tarball, so add exclusions. When we feed
                # upload-artifact multiple absolute pathnames, even just for
                # exclusion, it ends up creating several extraneous directory
                # levels within the artifact -- so try using only relative paths.
                # One problem: as of right now, our current directory os.getcwd()
                # is not the same as the initial working directory for this job
                # step, meaning paths relative to our os.getcwd() won't work for
                # the subsequent upload-artifact step. We're a couple directory
                # levels down. Try adjusting for those when specifying the base
                # for self.relpath().
                appbase = self.relpath(
                    self.get_dst_prefix(),
                    base=os.path.join(os.getcwd(), os.pardir, os.pardir),
                    symlink=True)
                self.set_github_output('viewer_app', appbase,
                                    # except for this stuff
                                    *(('!' + os.path.join(appbase, pattern))
                                        for pattern in (
                                                'secondlife-bin.*',
                                                '*_Setup.exe',
                                                '*.bat',
                                                '*.tar.xz')))

        # Plugin host application -- gated behind ENABLE_MEDIA_PLUGINS in CMake, off by
        # default (see the media plugin block below); path_optional() is a no-op rather
        # than a build error when that build didn't produce it.
        self.path_optional(os.path.join(os.pardir,
                                        'llplugin', 'slplugin', self.args['configuration'],
                                        "slplugin.exe"),
                           "slplugin.exe")

        # Get shared libs from the shared libs staging directory
        with self.prefix(src=os.path.join(self.args['build'], os.pardir,
                                          'sharedlibs', self.args['buildtype'])):
            # WebRTC libraries
            for libfile in (
                    'llwebrtc.dll',
            ):
                self.path(libfile)

            if self.args['discord'] == 'ON':
                self.path("discord_partner_sdk.dll")

            if self.args['openal'] == 'ON':
                # Get openal dll
                self.path("OpenAL32.dll")
                self.path("alut.dll")

            # For textures
            self.path("openjp2.dll")

            # These need to be installed as a SxS assembly, currently a 'private' assembly.
            # See http://msdn.microsoft.com/en-us/library/ms235291(VS.80).aspx
            self.path("msvcp140.dll")
            self.path_optional("msvcp140_1.dll")
            self.path_optional("msvcp140_2.dll")
            self.path_optional("msvcp140_atomic_wait.dll")
            self.path_optional("msvcp140_codecvt_ids.dll")
            self.path("vcruntime140.dll")
            self.path_optional("vcruntime140_1.dll")
            self.path_optional("vcruntime140_threads.dll")

            # SDL3
            self.path("SDL3.dll")

            # BugSplat
            if self.args.get('bugsplat'):
                self.path("BsSndRpt64.exe")
                self.path("BugSplat64.dll")
                self.path("BugSplatRc64.dll")

            if self.args['tracy'] == 'ON':
                with self.prefix(src=os.path.join(pkgdir, 'bin')):
                    self.path("tracy-profiler.exe")

        self.path(src="licenses-win32.txt", dst="licenses.txt")
        self.path("featuretable.txt")
        self.path("cube.dae")

        with self.prefix(src=pkgdir):
            self.path("ca-bundle.crt")

        # media_plugin_cef/libvlc/example (and the SLPlugin.exe that hosts them) are gated
        # behind ENABLE_MEDIA_PLUGINS in CMake -- off by default, since embedded-browser
        # media replaces them. path_optional() (rather than path()) means this stays a
        # no-op, not a build error, when that build produced none of these.
        with self.prefix(dst="llplugin"):
            with self.prefix(src=os.path.join(self.args['build'], os.pardir, 'media_plugins')):
                with self.prefix(src=os.path.join('cef', self.args['configuration'])):
                    self.path_optional("media_plugin_cef.dll")

                # Media plugins - LibVLC
                with self.prefix(src=os.path.join('libvlc', self.args['configuration'])):
                    self.path_optional("media_plugin_libvlc.dll")

                # Media plugins - Example (useful for debugging - not shipped with release viewer)
                if self.channel_type() != 'release':
                    with self.prefix(src=os.path.join('example', self.args['configuration'])):
                        self.path_optional("media_plugin_example.dll")

        with self.prefix(dst="SLCefProducer"):
            # Embedded-browser CEF producer, launched/monitored by the Viewer itself --
            # lives in its own directory (not next to secondlife-bin.exe) so it sits
            # alongside the CEF runtime files below that it needs. Split from the former
            # combined SLMediaProducer 2026-09-30 for licensing reasons (see
            # doc/Embedded_Browser.md) -- see the separate SLVlcProducer block below for
            # the sibling LibVLC-only producer this no longer bundles.
            with self.prefix(src=os.path.join(self.args['build'], os.pardir,
                                              'llcefproducer', self.args['configuration'])):
                self.path("SLCefProducer.exe")

            # CEF runtime files - debug
            # CEF runtime files - not debug (release, relwithdebinfo etc.)
            config = 'debug' if self.args['configuration'].lower() == 'debug' else 'release'
            with self.prefix(src=os.path.join(pkgdir, 'bin', config)):
                self.path("chrome_elf.dll")
                self.path("d3dcompiler_47.dll")
                self.path("dxcompiler.dll")
                # path_optional(): CEF 158 dropped dxil.dll from its Windows Release/
                # folder (confirmed by inspecting the package directly) -- dxcompiler.dll
                # is still shipped, so this was presumably folded into/made unnecessary
                # by Chromium's own DirectX shader compiler changes between CEF versions,
                # not a packaging mistake on our side. Keep this file's own file set
                # resilient to drifting again on a future CEF bump.
                self.path_optional("dxil.dll")
                self.path("libcef.dll")
                self.path("v8_context_snapshot.bin")
                self.path("vk_swiftshader.dll")
                self.path("vk_swiftshader_icd.json")
                self.path("vulkan-1.dll")
                # dullahan_host.exe (the legacy media_plugin_cef's own CEF subprocess
                # helper) is deliberately not copied here -- SLCefProducer.exe re-execs
                # itself for that instead (llCefBrowserLib::ExecuteSubProcess()). Not
                # path_optional(): dullahan_host.exe ships inside the CEF package itself,
                # so it always exists on disk regardless of ENABLE_MEDIA_PLUGINS -- only
                # an unconditional skip actually omits it. Uncomment if
                # ENABLE_MEDIA_PLUGINS is ever turned back on.
                #self.path("dullahan_host.exe")

            # MSVC DLLs needed for CEF and have to be in same directory as plugin
            with self.prefix(src=os.path.join(self.args['build'], os.pardir,
                                              'sharedlibs', self.args['buildtype'])):
                self.path("msvcp140.dll")
                self.path("vcruntime140.dll")
                self.path_optional("vcruntime140_1.dll")

            # CEF files common to all configurations
            with self.prefix(src=os.path.join(pkgdir, 'resources')):
                self.path("chrome_100_percent.pak")
                self.path("chrome_200_percent.pak")
                self.path("resources.pak")
                self.path("icudtl.dat")

            with self.prefix(src=os.path.join(pkgdir, 'resources', 'locales'), dst='locales'):
                # Since CEF 151: each locale below also ships grammatical-gender
                # variants (_FEMININE/_MASCULINE/_NEUTER, a newer Chromium ICU
                # message-formatting feature) alongside the base .pak -- included
                # here too for completeness, same locale set as before.
                locales = [
                    "am", "ar", "bg", "bn", "ca", "cs", "da", "de", "el",
                    "en-GB", "en-US", "es-419", "es", "et", "fa", "fi", "fil",
                    "fr", "gu", "he", "hi", "hr", "hu", "id", "it", "ja", "kn",
                    "ko", "lt", "lv", "ml", "mr", "ms", "nb", "nl", "pl",
                    "pt-BR", "pt-PT", "ro", "ru", "sk", "sl", "sr", "sv", "sw",
                    "ta", "te", "th", "tr", "uk", "vi", "zh-CN", "zh-TW",
                ]
                for locale in locales:
                    self.path("%s.pak" % locale)
                    for gender in ("FEMININE", "MASCULINE", "NEUTER"):
                        self.path("%s_%s.pak" % (locale, gender))

        with self.prefix(dst="SLVlcProducer"):
            # Embedded-browser LibVLC producer (RTSP/RTMP/MMS -- media CEF cannot play),
            # launched/monitored by the Viewer itself -- its own standalone directory and
            # process, separate from SLCefProducer above, since the 2026-09-30 producer
            # split (the vendored libvlc package is GPL v2, this project is LGPL v2.1 --
            # see doc/Embedded_Browser.md for the full rationale).
            with self.prefix(src=os.path.join(self.args['build'], os.pardir,
                                              'llvlcproducer', self.args['configuration'])):
                self.path("SLVlcProducer.exe")

            # MSVC DLLs needed for libvlc and have to be in same directory as the exe --
            # this producer has no CEF runtime dependency at all, so needs nothing else
            # from the pkgdir/bin block above.
            with self.prefix(src=os.path.join(self.args['build'], os.pardir,
                                              'sharedlibs', self.args['buildtype'])):
                self.path("msvcp140.dll")
                self.path("vcruntime140.dll")
                self.path_optional("vcruntime140_1.dll")

                # LibVLC runtime -- SLVlcProducer.exe itself is the process that actually
                # links and calls into libvlc (LibVlcTabManager, for RTSP/etc playback,
                # and -- since Phase 2 of the licensing split, 2026-10-01 --
                # LLStreamingAudio_LibVLC's parcel-audio IPC client too, both reached
                # only via IPC now), so it needs its own copy here, same reasoning as the
                # MSVC DLLs just above. secondlife-bin.exe itself no longer links libvlc
                # at all -- there used to be a second, separate copy in the top-level
                # sharedlibs block above for its own direct linkage; removed along with
                # that linkage. process_directory() recurses through plugins/
                # automatically.
                self.path("libvlc.dll")
                self.path("libvlccore.dll")
                self.path("plugins")

        if not self.is_packaging_viewer():
            self.package_file = "copied_deps"

    def nsi_file_commands(self, install=True):
        def INSTDIR(path):
            # Note that '$INSTDIR' is purely textual here: we write
            # exactly that into the .nsi file for NSIS to interpret.
            # Pass the result through normpath() to handle the case in which
            # path is the empty string. On Windows, that produces "$INSTDIR\".
            # Unfortunately, if that's the last item on a line, NSIS takes
            # that as line continuation and misinterprets the following line.
            # Ensure we don't emit a trailing backslash.
            return os.path.normpath(os.path.join('$INSTDIR', path))

        result = []
        dest_files = [pair[1] for pair in self.file_list if pair[0] and os.path.isfile(pair[1])]
        # sort deepest hierarchy first
        dest_files.sort(key=lambda f: (f.count(os.path.sep), f), reverse=True)
        out_path = None
        for pkg_file in dest_files:
            pkg_file = os.path.normpath(pkg_file)
            rel_file = self.relpath(pkg_file)
            installed_dir = INSTDIR(os.path.dirname(rel_file))
            if install and installed_dir != out_path:
                out_path = installed_dir
                # emit SetOutPath every time it changes
                result.append('SetOutPath ' + out_path)
            if install:
                result.append('File ' + rel_file)
            else:
                result.append('Delete ' + INSTDIR(rel_file))

        # at the end of a delete, just rmdir all the directories
        if not install:
            deleted_file_dirs = [os.path.dirname(self.relpath(f)) for f in dest_files]
            # find all ancestors so that we don't skip any dirs that happened
            # to have no non-dir children
            deleted_dirs = set(itertools.chain.from_iterable(path_ancestors(d)
                                                             for d in deleted_file_dirs))
            # sort deepest hierarchy first
            for d in sorted(deleted_dirs, key=lambda f: (f.count(os.path.sep), f), reverse=True):
                result.append('RMDir ' + INSTDIR(d))

        return '\n'.join(result)

    def package_finish(self):
        # Check if we should use Velopack instead of NSIS
        # Note: as of 2026.01's release, we will be building with Velopack's one click install.
        # We maintain the legacy NSIS packaging mainly for TPVs at this point.
        if self.args.get('velopack', 'OFF') == 'ON':
            self.velopack_package_finish()
            return

        # NSIS packaging (legacy)
        self.nsis_package_finish()

    def velopack_package_finish(self):
        # packId determines install folder: %LocalAppData%\{packId}
        # Uses same naming as NSIS INSTNAME for channel separation
        pack_id = self.app_name_oneword()  # "SecondLife", "SecondLifeBeta", etc.
        # Velopack requires SemVer2. Use major.minor.patch-buildnumber so that
        # Velopack can distinguish builds and order them correctly.
        pack_version = '.'.join(self.args['version'][:3])
        if len(self.args['version']) > 3 and self.args['version'][3]:
            pack_version += '-' + self.args['version'][3]
        pack_title = pack_id  #Wrapper exe, don't use spaces
        pack_dir = self.get_dst_prefix()
        main_exe = self.final_exe()
        installer_base = self.installer_base_name()
        exclude_pattern = r'.*\.pdb|.*\.map|.*\.bat|.*\.exp|.*\.lib|.*\.nsi|.*\.tar\.xz|secondlife-bin\..*|.*_Setup\.exe|.*-Setup\.exe'

        # Channel-specific icon for the Velopack installer.
        # CMake copies icons/{channel}/secondlife.ico to res/ll_icon.ico at configure time.
        # Try the CMake-generated copy first, fall back to the source icon.
        icon_path = os.path.join(self.get_src_prefix(), 'res', 'll_icon.ico')
        if not os.path.exists(icon_path):
            icon_path = os.path.join(self.get_src_prefix(), self.icon_path(), 'secondlife.ico')

        # In CI, defer Velopack packaging to the sign step where Azure credentials
        # are available. Emit metadata as GitHub outputs so the sign step can run
        # vpk pack with --signTemplate, producing a package with signed executables.
        if os.getenv('GITHUB_ACTIONS'):
            # Copy the icon into pack_dir so it's included in the Windows-app artifact
            icon_filename = ''
            if os.path.exists(icon_path):
                icon_filename = os.path.basename(icon_path)
                icon_dest = os.path.join(pack_dir, icon_filename)
                shutil.copy2(icon_path, icon_dest)
                print("Copied icon %s to %s" % (icon_path, icon_dest))
            else:
                print("WARNING: Icon not found at %s" % icon_path)

            # Emit metadata for the sign step
            self.set_github_output('velopack_pack_id', pack_id)
            self.set_github_output('velopack_pack_version', pack_version)
            self.set_github_output('velopack_pack_title', pack_title)
            self.set_github_output('velopack_main_exe', main_exe)
            self.set_github_output('velopack_icon', icon_filename)
            self.set_github_output('velopack_installer_base', installer_base)
            self.set_github_output('velopack_exclude', exclude_pattern)
            # Set package_file so llmanifest's touched.bat logic doesn't crash
            self.package_file = installer_base + '_Setup.exe'
            print("CI mode: Velopack packaging deferred to sign step")
            return

        # Local builds: run vpk pack directly (unsigned)
        vpk_args = [
            'vpk', 'pack',
            '--packId', pack_id,
            '--packVersion', pack_version,
            '--packDir', pack_dir,
            '--mainExe', main_exe,
            '--packTitle', pack_title,
            '--exclude', exclude_pattern,
            # Suppress Velopack's built-in shortcut creation; we create our own
            # shortcuts in llvelopack.cpp on_after_install hook instead.
            '--shortcuts', '',
        ]

        # Add icon — CMake copies the channel-appropriate secondlife.ico to res/ll_icon.ico
        if os.path.exists(icon_path):
            print("Using icon: %s" % icon_path)
            vpk_args.extend(['--icon', icon_path])
        else:
            print("WARNING: Icon not found at %s — Setup.exe will have no icon" % icon_path)

        print("Running Velopack packaging: %s" % ' '.join(vpk_args))

        # Run vpk command
        import subprocess
        result = subprocess.run(vpk_args, cwd=os.path.dirname(pack_dir), capture_output=True, text=True)
        if result.stdout:
            print("vpk stdout: %s" % result.stdout)
        if result.stderr:
            print("vpk stderr: %s" % result.stderr)
        if result.returncode != 0:
            raise ManifestError("Velopack packaging failed with code %d" % result.returncode)

        # Velopack outputs to a Releases directory
        releases_dir = os.path.join(os.path.dirname(pack_dir), 'Releases')

        # Move the setup exe INTO pack_dir so it's included in the Windows-app artifact
        # IMPORTANT: Use hyphen format (-Setup.exe) to avoid the *_Setup.exe exclusion pattern
        # in viewer_app output (line ~538). The underscore pattern excludes NSIS installers
        # which are rebuilt during signing, but Velopack installers are created here.
        # Velopack creates: {packId}-win-Setup.exe
        velopack_setup = os.path.join(releases_dir, '%s-win-Setup.exe' % pack_id)
        self.package_file = installer_base + '_Setup.exe'
        our_setup = os.path.join(pack_dir, self.package_file)
        if os.path.exists(velopack_setup):
            shutil.move(velopack_setup, our_setup)
            print("Moved %s to %s" % (velopack_setup, our_setup))

        # Rename the portable zip to include the version number
        # Velopack creates: {packId}-win-Portable.zip
        velopack_portable = os.path.join(releases_dir, '%s-win-Portable.zip' % pack_id)
        if os.path.exists(velopack_portable):
            our_portable = os.path.join(releases_dir, installer_base + '_Portable.zip')
            shutil.move(velopack_portable, our_portable)
            print("Moved %s to %s" % (velopack_portable, our_portable))

        # Output the Releases directory path for artifact upload (contains nupkg, RELEASES for updates)
        self.set_github_output('velopack_releases', releases_dir)

    def nsis_package_finish(self):
        """Package the viewer using NSIS installer (legacy)"""
        # a standard map of strings for replacing in the templates
        substitution_strings = {
            'version' : '.'.join(self.args['version']),
            'version_short' : '.'.join(self.args['version'][:-1]),
            'version_dashes' : '-'.join(self.args['version']),
            'version_registry' : '%s(64)' % '.'.join(self.args['version']),
            'final_exe' : self.final_exe(),
            'flags':'',
            'app_name':self.app_name(),
            'app_name_oneword':self.app_name_oneword()
            }

        installer_file = self.installer_base_name() + '_Setup.exe'
        substitution_strings['installer_file'] = installer_file

        version_vars = """
        !define INSTEXE "%(final_exe)s"
        !define VERSION "%(version_short)s"
        !define VERSION_LONG "%(version)s"
        !define VERSION_DASHES "%(version_dashes)s"
        !define VERSION_REGISTRY "%(version_registry)s"
        !define VIEWER_EXE "%(final_exe)s"
        """ % substitution_strings

        if self.channel_type() == 'release':
            substitution_strings['caption'] = CHANNEL_VENDOR_BASE
        else:
            substitution_strings['caption'] = self.app_name() + ' ${VERSION}'

        inst_vars_template = """
            OutFile "%(installer_file)s"
            !define INSTNAME   "%(app_name_oneword)s"
            !define SHORTCUT   "%(app_name)s"
            !define URLNAME   "secondlife"
            Caption "%(caption)s"
            """

        engage_registry="SetRegView 64"
        program_files="!define MULTIUSER_USE_PROGRAMFILES64"

        # Dump the installers/windows directory into the raw app image tree
        # because NSIS needs those files. But don't use path() because we
        # don't want them installed with the viewer - they're only for use by
        # the installer itself.
        shutil.copytree(os.path.join(self.get_src_prefix(), 'installers', 'windows'),
                        os.path.join(self.get_dst_prefix(), 'installers', 'windows'),
                        dirs_exist_ok=True)

        tempfile = "secondlife_setup_tmp.nsi"
        # the following replaces strings in the nsi template
        # it also does python-style % substitution
        self.replace_in("installers/windows/installer_template.nsi", tempfile, {
                "%%VERSION%%":version_vars,
                # The template references "%%SOURCE%%\installers\windows\...".
                # Now that we've copied that directory into the app image
                # tree, we can just replace %%SOURCE%% with '.'.
                "%%SOURCE%%":'.',
                "%%INST_VARS%%":inst_vars_template % substitution_strings,
                "%%INSTALL_FILES%%":self.nsi_file_commands(True),
                "%%PROGRAMFILES%%":program_files,
                "%%ENGAGEREGISTRY%%":engage_registry,
                "%%DELETE_FILES%%":self.nsi_file_commands(False)})

        self.package_file = installer_file


class Darwin_x86_64_Manifest(ViewerManifest):
    build_data_json_platform = 'mac'
    address_size = 64

    def finish_build_data_dict(self, build_data_dict):
        build_data_dict.update({'Bundle Id':self.args['bundleid']})
        return build_data_dict

    def is_packaging_viewer(self):
        # darwin requires full app bundle packaging even for debugging.
        return True

    def is_rearranging(self):
        # That said, some stuff should still only be performed once.
        # Are either of these actions in 'actions'? Is the set intersection
        # non-empty?
        return bool(set(["package", "unpacked"]).intersection(self.args['actions']))

    def construct(self):
        # copy over the build result (this is a no-op if run within the xcode
        # script)
        self.path(os.path.join(self.args['configuration'], self.channel() + ".app"), dst="")

        pkgdir = os.path.join(self.args['build'], os.pardir, 'packages')
        relpkgdir = os.path.join(pkgdir, "lib", "release")
        debpkgdir = os.path.join(pkgdir, "lib", "debug")

        with self.prefix(src="", dst="Contents"):  # everything goes in Contents
            bugsplat_db = self.args.get('bugsplat')
            if bugsplat_db:
                # Inject Bugsplat's db into Info.plist if provided.
                Info_plist = self.dst_path_of("Info.plist")
                with open(Info_plist, 'rb') as f:
                    Info = plistlib.load(f)
                    # https://www.bugsplat.com/docs/platforms/os-x#configuration
                    Info["BugSplatDatabase"] = bugsplat_db
                    self.put_in_file(
                        plistlib.dumps(Info),
                        os.path.basename(Info_plist),
                        "Info.plist")

            # CEF framework goes inside Contents/Frameworks.
            # Remember where we parked this car.
            with self.prefix(src=relpkgdir, dst="Frameworks"):
                self.path("libndofdev.dylib")

                # No libvlc*.dylib* copy here any more -- secondlife-bin.exe no longer
                # links libvlc at all as of Phase 2 of the licensing split (2026-10-01).
                # LLStreamingAudio_LibVLC (llstreamingaudio_libvlc.cpp) is an IPC client
                # of SLVlcProducer now; see that process's own libvlc*.dylib* copy below.
                self.path("libSDL3.dylib") # gamecontrol

                if self.args.get('bugsplat'):
                    self.path2basename(relpkgdir, "BugsplatMac.framework")
                    self.path2basename(relpkgdir, "CrashReporter.framework")
                    self.path2basename(relpkgdir, "HockeySDK.framework")

                # OpenAL dylibs
                if self.args['openal'] == 'ON':
                    for libfile in (
                                "libopenal.dylib",
                                "libalut.dylib",
                                ):
                        self.path(libfile)

                # WebRTC libraries
                with self.prefix(src=os.path.join(self.args['build'], os.pardir,
                                          'sharedlibs', self.args['buildtype'], 'Resources')):
                    for libfile in (
                            'libllwebrtc.dylib',
                    ):
                        self.path(libfile)

            with self.prefix(dst="MacOS"):
                executable = self.dst_path_of(self.channel())
                if self.args.get('bugsplat'):
                    # According to Apple Technical Note TN2206:
                    # https://developer.apple.com/library/archive/technotes/tn2206/_index.html#//apple_ref/doc/uid/DTS40007919-CH1-TNTAG207
                    # "If an app uses @rpath or an absolute path to link to a
                    # dynamic library outside of the app, the app will be
                    # rejected by Gatekeeper. ... Neither the codesign nor the
                    # spctl tool will show the error."
                    # (Thanks, Apple. Maybe fix spctl to warn?)
                    # The BugsplatMac framework embeds @rpath, which is
                    # causing scary Gatekeeper popups at viewer start. Work
                    # around this by changing the reference baked into our
                    # viewer. The install_name_tool -change option needs the
                    # previous value. Instead of guessing -- which might
                    # silently be defeated by a BugSplat SDK update that
                    # changes their baked-in @rpath -- ask for the path
                    # stamped into the framework.
                    # Let exception, if any, propagate -- if this doesn't
                    # work, we need the build to noisily fail!
                    oldpath = subprocess.check_output(
                        ['objdump', '--macho', '--dylib-id', '--non-verbose',
                         os.path.join(relpkgdir, "HockeySDK.framework", "HockeySDK")],
                        text=True
                        ).splitlines()[-1]  # take the last line of output
                    self.run_command(
                        ['install_name_tool', '-change', oldpath,
                         '@executable_path/../Frameworks/HockeySDK.framework/HockeySDK',
                         executable])
                    oldpath = subprocess.check_output(
                        ['objdump', '--macho', '--dylib-id', '--non-verbose',
                         os.path.join(relpkgdir, "CrashReporter.framework", "CrashReporter")],
                        text=True
                        ).splitlines()[-1]  # take the last line of output
                    self.run_command(
                        ['install_name_tool', '-change', oldpath,
                         '@executable_path/../Frameworks/CrashReporter.framework/CrashReporter',
                         executable])
                    oldpath = subprocess.check_output(
                        ['objdump', '--macho', '--dylib-id', '--non-verbose',
                         os.path.join(relpkgdir, "BugsplatMac.framework", "BugsplatMac")],
                        text=True
                        ).splitlines()[-1]  # take the last line of output
                    self.run_command(
                        ['install_name_tool', '-change', oldpath,
                         '@executable_path/../Frameworks/BugsplatMac.framework/BugsplatMac',
                         executable])

                # NOTE: the -S argument to strip causes it to keep
                # enough info for annotated backtraces (i.e. function
                # names in the crash log). 'strip' with no arguments
                # yields a slightly smaller binary but makes crash
                # logs mostly useless. This may be desirable for the
                # final release. Or not.
                if ("package" in self.args['actions'] or
                    "unpacked" in self.args['actions']):
                    self.run_command(
                        ['strip', '-S', executable])

            with self.prefix(dst="Resources"):
                # defer cross-platform file copies until we're in the
                # nested Resources directory
                super().construct()

                # need .icns file referenced by Info.plist
                with self.prefix(src=self.icon_path(), dst="") :
                    self.path("secondlife.icns")

                with self.prefix(src_dst="cursors_mac"):
                    self.path("*.tif")

                self.path("licenses-mac.txt", dst="licenses.txt")
                self.path("featuretable_mac.txt")
                self.path("cube.dae")

                with self.prefix(src=pkgdir,dst=""):
                    self.path("ca-bundle.crt")

                # Translations
                self.path("English.lproj/language.txt")
                self.replace_in(src="English.lproj/InfoPlist.strings",
                                dst="English.lproj/InfoPlist.strings",
                                searchdict={'%%VERSION%%':'.'.join(self.args['version'])}
                                )
                self.path("German.lproj")
                self.path("Japanese.lproj")
                self.path("Korean.lproj")
                self.path("da.lproj")
                self.path("es.lproj")
                self.path("fr.lproj")
                self.path("hu.lproj")
                self.path("it.lproj")
                self.path("nl.lproj")
                self.path("pl.lproj")
                self.path("pt.lproj")
                self.path("ru.lproj")
                self.path("tr.lproj")
                self.path("uk.lproj")
                self.path("zh-Hans.lproj")

                def path_optional(src, dst):
                    """
                    For a number of our self.path() calls, not only do we want
                    to deal with the absence of src, we also want to remember
                    which were present. Return either an empty list (absent)
                    or a list containing dst (present). Concatenate these
                    return values to get a list of all libs that are present.
                    """
                    # This was simple before we started needing to pass
                    # wildcards. Fortunately, self.path() ends up appending a
                    # (source, dest) pair to self.file_list for every expanded
                    # file processed. Remember its size before the call.
                    #
                    # Delegates to self.path_optional() (the base-class
                    # method), not self.path(): this closure was pre-existing
                    # but dead code (defined, never called) until this
                    # embedded-browser work started calling it -- it used to
                    # call self.path() here, which still appends to
                    # self.missing on a miss even though it doesn't raise, so
                    # finish() would later raise MissingError anyway despite
                    # this closure's own graceful-looking try/except. The
                    # Windows manifest's self.path_optional() calls elsewhere
                    # in this file don't have that problem because that base
                    # method's own miss branch never touches self.missing.
                    oldlen = len(self.file_list)
                    try:
                        self.path_optional(src, dst)
                        # The dest appended to self.file_list has been prepended
                        # with self.get_dst_prefix(). Strip it off again.
                        added = [os.path.relpath(d, self.get_dst_prefix())
                                 for s, d in self.file_list[oldlen:]]
                    except MissingError as err:
                        print("Warning: "+err.msg, file=sys.stderr)
                        added = []
                    if not added:
                        print("Skipping %s" % dst)
                    return added

                # dylibs is a list of all the .dylib files we expect to need
                # in our bundled sub-apps. For each of these we'll create a
                # symlink from sub-app/Contents/Resources to the real .dylib.
                # Need to get the llcommon dll from any of the build directories as well.
                libfile_parent = self.get_dst_prefix()
                dylibs=[]

                # Discord social SDK
                if self.args['discord'] == 'ON':
                    for libfile in (
                                "libdiscord_partner_sdk.dylib",
                                ):
                        self.path2basename(relpkgdir, libfile)

                # our apps -- SLPlugin.app (and everything under it, below) is
                # gated behind ENABLE_MEDIA_PLUGINS in CMake (off by default --
                # embedded-browser media replaces it); path_optional() (not
                # path2basename()/path()) means this stays a no-op, not a
                # build error, when that build produced none of these. Never
                # caught until now because nobody had actually configured
                # this branch on Darwin since that default changed -- see
                # SLCefProducer/SLVlcProducer's own copy blocks below for the real,
                # always-built embedded-browser equivalent.
                executable_path = {}
                embedded_apps = [ (os.path.join("llplugin", "slplugin"), "SLPlugin.app") ]
                for app_bld_dir, app in embedded_apps:
                    if path_optional(os.path.join(os.pardir, app_bld_dir,
                                                  self.args['configuration'], app),
                                     app):
                        executable_path[app] = \
                            self.dst_path_of(os.path.join(app, "Contents", "MacOS"))

                # Dullahan helper apps go inside SLPlugin.app -- gated on
                # SLPlugin.app itself actually having been found above, since
                # every path_optional() call in here reads from pkgdir/
                # media_plugins, which exist regardless of ENABLE_MEDIA_PLUGINS
                # (they're shared with the always-built embedded-browser path).
                # Without this gate, a normal ENABLE_MEDIA_PLUGINS=OFF build
                # still copied a full, unsigned Chromium Embedded Framework.framework
                # (plus long-removed DullahanHelper.app references) into a
                # SLPlugin.app that has no Info.plist/MacOS/SLPlugin of its own --
                # a broken, phantom nested bundle that made notarization fail.
                if executable_path.get("SLPlugin.app"):
                    with self.prefix(dst=os.path.join(
                        "SLPlugin.app", "Contents", "Frameworks")):
                        # copy CEF plugin
                        path_optional("../media_plugins/cef/" + self.args['configuration'] +
                                      "/media_plugin_cef.dylib", "media_plugin_cef.dylib")

                        # copy LibVLC plugin
                        path_optional("../media_plugins/libvlc/" + self.args['configuration'] +
                                      "/media_plugin_libvlc.dylib", "media_plugin_libvlc.dylib")

                        # CEF framework and vlc libraries goes inside Contents/Frameworks.
                        with self.prefix(src=os.path.join(pkgdir, 'lib', 'release')):
                            path_optional("Chromium Embedded Framework.framework",
                                          "Chromium Embedded Framework.framework")
                            path_optional("DullahanHelper.app", "DullahanHelper.app")
                            path_optional("DullahanHelper (Alerts).app", "DullahanHelper (Alerts).app")
                            path_optional("DullahanHelper (GPU).app", "DullahanHelper (GPU).app")
                            path_optional("DullahanHelper (Renderer).app", "DullahanHelper (Renderer).app")
                            path_optional("DullahanHelper (Plugin).app", "DullahanHelper (Plugin).app")

                            # Copy libvlc
                            path_optional("libvlc*.dylib*", "libvlc*.dylib*")
                            # copy LibVLC plugins folder
                            with self.prefix(src='plugins', dst="plugins"):
                                path_optional("*.dylib", "*.dylib")
                                path_optional("plugins.dat", "plugins.dat")

                # SLCefProducer: the embedded-browser CEF producer, launched/
                # monitored by the Viewer itself, always built (unlike the legacy
                # plugin path above) -- see the Windows manifest's own identical
                # SLCefProducer block for the non-macOS-specific rationale. Split
                # from the former combined SLMediaProducer 2026-09-30 for licensing
                # reasons (see doc/Embedded_Browser.md) -- see the separate
                # SLVlcProducer block below for the sibling LibVLC-only producer
                # this no longer bundles.
                #
                # Not its own .app bundle (unlike SLPlugin.app above): CEF's
                # sub-process model on macOS normally needs one (see
                # llcefbrowser's own src/host/llCefBrowserHost.cpp), but this
                # project runs with USE_SANDBOX=Off everywhere already (see
                # llCefBrowserLibInitOptions::noSandbox's own default and
                # llcefproducer.cpp's init), so SLCefProducer uses the
                # same single-executable re-exec model Windows/Linux already
                # use instead (llCefBrowserLib::ExecuteSubProcess(), driven by
                # an explicit browser_subprocess_path pointing at itself --
                # see llcefproducer.cpp's own macOS-specific init options).
                # Simpler, and consistent with every other platform, rather
                # than deploying 5 separate helper .app bundles for a
                # sandboxed architecture this project doesn't use.
                with self.prefix(dst="SLCefProducer"):
                    self.path2basename(os.path.join(os.pardir, 'llcefproducer',
                                                    self.args['configuration']),
                                       "SLCefProducer")

                # SLVlcProducer: the embedded-browser LibVLC producer -- RTSP/RTMP/MMS
                # media CEF cannot play, and (since Phase 2 of the licensing split,
                # 2026-10-01) LLStreamingAudio_LibVLC's parcel-audio IPC client too --
                # launched/monitored by the Viewer itself, its own standalone directory
                # and process, separate from SLCefProducer above.
                with self.prefix(dst="SLVlcProducer"):
                    self.path2basename(os.path.join(os.pardir, 'llvlcproducer',
                                                    self.args['configuration']),
                                       "SLVlcProducer")

                    # libvlc*.dylib* is bundled directly alongside this executable (see
                    # indra/llvlcproducer/CMakeLists.txt's own @executable_path rpath,
                    # no ../.. detour needed). secondlife-bin.exe no longer links libvlc
                    # at all, so this is the only libvlc*.dylib* copy in the whole
                    # package now (besides the legacy, ENABLE_MEDIA_PLUGINS-gated
                    # SLPlugin.app path above, off by default).
                    with self.prefix(src=relpkgdir):
                        path_optional("libvlc*.dylib*", "libvlc*.dylib*")
                        with self.prefix(src='plugins', dst="plugins"):
                            path_optional("*.dylib", "*.dylib")
                            path_optional("plugins.dat", "plugins.dat")

                # The framework itself lives one level up from SLCefProducer's
                # own executable -- @executable_path/../Frameworks/... is a
                # hard, build-time dyld dependency (see llcefbrowser's own
                # CMakeLists.txt), not something llCefBrowserLibInitOptions'
                # frameworkDirPath can redirect; it has to physically exist at
                # exactly this relative path or SLCefProducer fails to even
                # launch (confirmed the hard way against the example apps).
                #
                # No separate copy of resources.pak/icudtl.dat/locales here --
                # unlike Windows/Linux, the macOS CEF distribution only ships
                # those inside the framework's own Contents/Resources (nothing
                # loose in lib/release/ at all, confirmed against llcefbrowser's
                # own build-cmd.sh packaging steps); llcefproducer.cpp points
                # resourcesDirPath straight at that framework Resources dir,
                # same as llcefbrowser's own example apps already do.
                #
                # llcefbrowser isn't published as a real darwin64 autobuild
                # package yet, so a normal build has nothing under pkgdir for
                # it at all -- LLCEFBROWSER_LOCAL_BUILD_DIR (see
                # EmbeddedBrowser.cmake's own identical override, used the
                # same way at configure time) lets local dev/testing pull the
                # framework straight from that repo's own stage dir instead.
                # Once a real package exists, its own lib/release/* manifest
                # lands in pkgdir like any other installable and this falls
                # back to that automatically.
                cef_lib_release_dir = os.path.join(
                    os.environ.get('LLCEFBROWSER_LOCAL_BUILD_DIR') or pkgdir,
                    'lib', 'release')
                with self.prefix(dst="Frameworks"):
                    with self.prefix(src=cef_lib_release_dir):
                        self.path("Chromium Embedded Framework.framework")


    def package_finish(self):
        imagename = self.installer_base_name_mac()
        self.set_github_output('imagename', imagename)
        finalname = imagename + ".dmg"
        self.package_file = finalname

        RUNNER_TEMP = os.getenv('RUNNER_TEMP')
        # When running as a GitHub Action job, RUNNER_TEMP is the recommended
        # temp directory. If we're not running on GitHub, don't create this
        # temp directory or this tarball: we don't clean them up, trusting
        # that the runner is itself transient. On a dev machine, that would
        # result in temp-directory clutter.
        if RUNNER_TEMP:
            # Per GitHub's actions/upload-artifact documentation
            # https://github.com/actions/upload-artifact#maintaining-file-permissions-and-case-sensitive-files
            # we must package the app bundle with tar before posting as an
            # artifact. Posting individual files follows symlinks, which
            # causes problems, especially with frameworks: a framework's top
            # level must contain symlinks into its Versions/Current, which
            # must itself be a symlink to some specific Versions subdir.
            tarpath = os.path.join(RUNNER_TEMP, "viewer.tar.xz")
            print(f'Creating {tarpath} from {self.get_dst_prefix()}')
            with tarfile.open(tarpath, mode="w:xz") as tarball:
                # Store in the tarball as just 'Second Life Mumble.app'
                # instead of 'Users/someone/.../newview/Release/Second...'
                # It's at this point that we rename 'Second Life Release.app'
                # to 'Second Life Viewer.app'.
                tarball.add(self.get_dst_prefix(),
                            arcname=self.app_name() + ".app")
            self.set_github_output_path('viewer_app', tarpath)

        # Generate Velopack update packages if enabled
        # This creates the nupkg and RELEASES files needed for auto-updates
        # Distribution is still via DMG, but updates use Velopack
        if self.args.get('velopack', 'OFF') == 'ON':
            self.velopack_package_finish()

    def velopack_package_finish(self):
        """Generate Velopack update packages for macOS.

        This creates the nupkg and releases.json files needed for auto-updates.
        Distribution is still via DMG - Velopack only handles the update infrastructure.
        """
        # packId determines install identification - same as Windows for consistency
        pack_id = self.app_name_oneword()  # "SecondLife", "SecondLifeBeta", etc.
        # Velopack requires SemVer2. Use major.minor.patch-buildnumber so that
        # Velopack can distinguish builds and order them correctly.
        pack_version = '.'.join(self.args['version'][:3])
        if len(self.args['version']) > 3 and self.args['version'][3]:
            pack_version += '-' + self.args['version'][3]
        pack_title = self.app_name()  # Display name with spaces

        # The .app bundle path (e.g., "/path/to/Second Life Release.app")
        app_bundle = self.get_dst_prefix()
        # Bundle ID from args (e.g., "com.secondlife.viewer")
        bundle_id = self.args.get('bundleid', 'com.secondlife.indra.viewer')

        # Icon path for macOS
        icon_path = os.path.join(self.get_src_prefix(), self.icon_path(), 'secondlife.icns')

        # The main executable inside Contents/MacOS/ is named after the channel
        main_exe = self.channel()

        # In CI, defer Velopack packaging to the sign step where code signing
        # credentials are available. Emit metadata as GitHub outputs so the
        # sign step can run vpk pack after signing the app bundle.
        if os.getenv('GITHUB_ACTIONS'):
            self.set_github_output('velopack_mac_pack_id', pack_id)
            self.set_github_output('velopack_mac_pack_version', pack_version)
            self.set_github_output('velopack_mac_pack_title', pack_title)
            self.set_github_output('velopack_mac_main_exe', main_exe)
            self.set_github_output('velopack_mac_bundle_id', bundle_id)
            print("CI mode: macOS Velopack packaging deferred to sign step")
            return

        # Local builds: run vpk pack directly (unsigned)

        # Parent directory containing the .app bundle - this is where we run vpk from
        # and where the Releases directory will be created
        work_dir = os.path.dirname(app_bundle)

        # Output directory for releases - clean it first to avoid version conflicts
        releases_dir = os.path.join(work_dir, 'Releases')
        if os.path.exists(releases_dir):
            print("Cleaning existing Releases directory: %s" % releases_dir)
            shutil.rmtree(releases_dir)

        # Build vpk command for macOS
        # See: https://docs.velopack.io/reference/cli/content/vpk-osx
        vpk_args = [
            'vpk', 'pack',
            '--packId', pack_id,
            '--packVersion', pack_version,
            '--packDir', app_bundle,
            '--packTitle', pack_title,
            '--mainExe', main_exe,  # Executable name inside Contents/MacOS/
            '--bundleId', bundle_id,
            '--outputDir', releases_dir,
            '--noInst',  # Don't generate .pkg installer - we use DMG for distribution
            '--verbose',  # Show detailed output
        ]

        # Add icon if exists
        if os.path.exists(icon_path):
            vpk_args.extend(['--icon', icon_path])

        print("Running Velopack packaging for macOS:")
        print("  Command: %s" % ' '.join(vpk_args))
        print("  Working directory: %s" % work_dir)
        print("  App bundle: %s" % app_bundle)
        print("  Main executable: %s" % main_exe)

        # Run vpk command
        result = subprocess.run(vpk_args, cwd=work_dir, capture_output=True, text=True)

        # Always print output for debugging
        if result.stdout:
            print("vpk stdout:\n%s" % result.stdout)
        if result.stderr:
            print("vpk stderr:\n%s" % result.stderr)

        if result.returncode != 0:
            raise ManifestError("Velopack packaging failed with code %d" % result.returncode)

        # Verify the Releases directory was created and contains expected files
        if not os.path.exists(releases_dir):
            raise ManifestError("Velopack releases directory not found: %s" % releases_dir)

        # List what was created
        releases_contents = os.listdir(releases_dir)
        print("Velopack releases directory contents: %s" % releases_contents)

        # Verify we have the expected files (nupkg and releases JSON)
        nupkg_files = [f for f in releases_contents if f.endswith('.nupkg')]
        json_files = [f for f in releases_contents if f.endswith('.json')]

        if not nupkg_files:
            raise ManifestError("No .nupkg files found in releases directory")
        if not json_files:
            raise ManifestError("No releases JSON files found in releases directory")

        print("Generated %d nupkg file(s): %s" % (len(nupkg_files), nupkg_files))
        print("Generated %d JSON file(s): %s" % (len(json_files), json_files))

        # Output the Releases directory path for artifact upload
        self.set_github_output('velopack_releases', releases_dir)
        print("Velopack releases directory: %s" % releases_dir)


class LinuxManifest(ViewerManifest):
    build_data_json_platform = 'lnx'

    def construct(self):
        super(LinuxManifest, self).construct()

        pkgdir = os.path.join(self.args['build'], os.pardir, 'packages')
        if "package_dir" in self.args:
            pkgdir = self.args['package_dir']

        relpkgdir = os.path.join(pkgdir, "lib", "release")
        debpkgdir = os.path.join(pkgdir, "lib", "debug")

        self.path("licenses-linux.txt","licenses.txt")
        with self.prefix("linux_tools"):
            self.path("wrapper.sh","secondlife")
            with self.prefix(dst="etc"):
                self.path("handle_secondlifeprotocol.sh")
                self.path("register_secondlifeprotocol.sh")
                self.path("refresh_desktop_app_entry.sh")
            self.path("install.sh")

        with self.prefix(dst="bin"):
            self.path("secondlife-bin","do-not-directly-run-secondlife-bin")
            # SLPlugin (the legacy plugin host) is gated behind
            # ENABLE_MEDIA_PLUGINS in CMake, off by default -- embedded-
            # browser media replaces it. path_optional() (the same fix
            # already applied to the media_plugin_*.so copies just below)
            # means this stays a no-op, not a packaging failure, when that
            # build produced no SLPlugin at all -- path2basename() (the
            # previous, non-optional call here) has no _optional variant of
            # its own, so this is its two-argument path()-call equivalent.
            self.path_optional(os.path.join("../llplugin/slplugin", "SLPlugin"), "SLPlugin")
            #this copies over the python wrapper script, associated utilities and required libraries, see SL-321, SL-322 and SL-323
            #with self.prefix(src="../viewer_components/manager", dst=""):
            #    self.path("*.py")

        # recurses, packaged again
        self.path("res-sdl")

        # We  copy ll_icon.BMP in CMakeLists.txt to newview/res-sdl and this will let the above self.path step take  care of copying
        # the correct branded icon
        # Get the icons based on the channel type
        icon_path = self.icon_path()
        print("DEBUG: icon_path '%s'" % icon_path)
        with self.prefix(src=icon_path) :
            self.path("secondlife_256.png","secondlife_icon.png")
            with self.prefix(dst="res-sdl") :
                self.path("secondlife_256.BMP","ll_icon.BMP")

        with self.prefix(src=os.path.join(self.args['build'], os.pardir, "llwebrtc" ), dst="lib"):
            self.path("libllwebrtc.so")

        # media_plugin_cef/libvlc/gstreamer10/example are gated behind ENABLE_MEDIA_PLUGINS
        # in CMake -- off by default, since embedded-browser media replaces them.
        # path_optional() (rather than path()) means this stays a no-op, not a build error,
        # when that build produced none of these -- matches the Windows/Darwin manifests'
        # own identical reasoning (these used to be unconditional path() calls here, which
        # would already fail packaging on a normal ENABLE_MEDIA_PLUGINS=OFF Linux build;
        # never caught until now since nobody had actually packaged this branch on Linux
        # since that default changed). These plugins' own CEF runtime dependency (the old
        # "dullahan"/cef-bin package, referenced directly below this block previously) was
        # removed from this repo entirely -- nothing provides libcef.so/dullahan_host/etc.
        # for this legacy path on any platform any more; SLCefProducer/SLVlcProducer
        # below are this project's real, shipping CEF/LibVLC integration instead.
        with self.prefix(dst="bin/llplugin"):
            with self.prefix(src=os.path.join(self.args['build'], os.pardir, 'media_plugins')):
                with self.prefix(src='cef'):
                    self.path_optional("libmedia_plugin_cef.so")

                # Media plugins - LibVLC
                with self.prefix(src='libvlc'):
                    self.path_optional("libmedia_plugin_libvlc.so")

                # GStreamer 1.0 Media Plugin
                with self.prefix(src='gstreamer10'):
                    self.path_optional("libmedia_plugin_gstreamer10.so")

                # Media plugins - Example (useful for debugging - not shipped with release viewer)
                if self.channel_type() != 'release':
                    with self.prefix(src='example'):
                        self.path_optional("libmedia_plugin_example.so")

        # SLCefProducer: the embedded-browser CEF producer, launched/monitored by the
        # Viewer itself, always built (unlike the legacy plugin path above) -- see the
        # Windows manifest's own identical SLCefProducer block for the non-Linux-specific
        # rationale. Split from the former combined SLMediaProducer 2026-09-30 for
        # licensing reasons (see doc/Embedded_Browser.md) -- see the separate
        # bin/SLVlcProducer block below for the sibling LibVLC-only producer this no
        # longer bundles. Lives in its own bin/SLCefProducer/ directory (matching
        # LLDir_Linux::getSLCefProducerLauncher()'s own getExecutableDir()-relative path),
        # not directly in bin/ alongside secondlife-bin, so it sits next to the CEF runtime
        # files below that it needs -- no separate rpath-reachable "Frameworks"-style
        # directory the way Darwin needs (see llcefproducer/CMakeLists.txt's own $ORIGIN
        # rpath comment).
        #
        # Sourced from llcefbrowser's own real autobuild package (built by its linux64
        # build-cmd.sh case) -- not the removed dullahan/cef-bin package the code just above
        # this block used to (and no longer can) pull CEF runtime files from.
        with self.prefix(dst="bin/SLCefProducer"):
            with self.prefix(src=os.path.join(self.args['build'], os.pardir, 'llcefproducer')):
                self.path("SLCefProducer")

            with self.prefix(src=os.path.join(pkgdir, 'bin', 'release')):
                self.path("libcef.so")
                self.path("libvk_swiftshader.so")
                self.path("libvulkan.so.1")
                self.path("v8_context_snapshot.bin")
                self.path("vk_swiftshader_icd.json")
                self.path("chrome-sandbox")

            with self.prefix(src=os.path.join(pkgdir, 'resources')):
                self.path("chrome_100_percent.pak")
                self.path("chrome_200_percent.pak")
                self.path("resources.pak")
                self.path("icudtl.dat")

            with self.prefix(src=os.path.join(pkgdir, 'resources', 'locales'), dst='locales'):
                self.path("*.pak")

        # SLVlcProducer: the embedded-browser LibVLC producer (RTSP/RTMP/MMS -- media CEF
        # cannot play), launched/monitored by the Viewer itself -- its own standalone
        # bin/SLVlcProducer/ directory and process, separate from SLCefProducer above,
        # since the 2026-09-30 producer split. No libvlc copy here (unlike Windows/
        # Darwin): ll::libvlc on Linux links against the system's own installed libvlc
        # via pkg-config (see LibVLCPlugin.cmake), not a vendored binary -- confirmed
        # there is no linux64 entry for the vlc-bin package in autobuild.xml at all, so
        # there is nothing of ours to copy here either way.
        with self.prefix(dst="bin/SLVlcProducer"):
            with self.prefix(src=os.path.join(self.args['build'], os.pardir, 'llvlcproducer')):
                self.path("SLVlcProducer")

        self.path("featuretable_linux.txt")
        self.path("cube.dae")

        with self.prefix(src=pkgdir, dst="bin"):
            self.path("ca-bundle.crt")

    def package_finish(self):
        installer_name = self.installer_base_name()

        # When running as a GitHub Action job, RUNNER_TEMP is defined as the tmp dir
        RUNNER_TEMP = os.getenv('RUNNER_TEMP')

        self.strip_binaries()

        # Fix access permissions
        self.run_command(['find', self.get_dst_prefix(),
                          '-type', 'd', '-exec', 'chmod', '755', '{}', ';'])
        for old, new in ('0700', '0755'), ('0500', '0555'), ('0600', '0644'), ('0400', '0444'):
            self.run_command(['find', self.get_dst_prefix(),
                              '-type', 'f', '-perm', old,
                              '-exec', 'chmod', new, '{}', ';'])
        self.package_file = installer_name + '.tar.xz'

        # temporarily move directory tree so that it has the right
        # name in the tarfile
        realname = self.get_dst_prefix()
        versionedName = self.build_path_of(installer_name)

        tarName = versionedName + ".tar.xz"

        # If using a github runner we divert packaging a little. Considering this wil be a VM/docker image
        # we can just pack the final installer into RUNNER_TEMP and not into the usual stop we'd pick when
        # not building a GHA release
        if RUNNER_TEMP:
            tarName = os.path.join(RUNNER_TEMP, self.package_file)

        self.run_command(["mv", realname, versionedName])

        try:
            # only create tarball if it's a release build.
            if self.args['buildtype'].lower() == 'release':
                # --numeric-owner hides the username of the builder for
                # security etc.
                self.run_command(['tar', '-C', self.get_build_prefix(),
                                  '--numeric-owner', '-cJf',
                                 tarName, installer_name])
                self.set_github_output_path('viewer_app', tarName)
            else:
                print("Skipping %s.tar.xz for non-Release build (%s)" % \
                      (installer_name, self.args['buildtype']))
        finally:
            self.run_command(["mv", versionedName, realname])

    def strip_binaries(self):
        if self.args['buildtype'].lower() == 'release' and self.is_packaging_viewer():
            print("* Going strip-crazy on the packaged binaries, since this is a Release build")
            # makes some small assumptions about our packaged dir structure
            self.run_command(
                ["find"] +
                [os.path.join(self.get_dst_prefix(), dir) for dir in ('bin', 'lib')] +
                ['-type', 'f', '!', '-name', '*.py',
                 '!', '-name', '*.pak',
                 '!', '-name', '*.bin',
                 '!', '-name', '*.dat',
                 '!', '-name', '*.crt',
                 '!', '-name', '*.dll',
                 '!', '-name', '*.lib',
                 '!', '-name', '*.json',
                 '!', '-name', 'update_install', '-exec', 'strip', '-S', '{}', ';'])

class Linux_x86_64_Manifest(LinuxManifest):
    address_size = 64

    def construct(self):
        super(Linux_x86_64_Manifest, self).construct()

        pkgdir = os.path.join(self.args['build'], os.pardir, 'packages')
        if "package_dir" in self.args:
            pkgdir = self.args['package_dir']

        relpkgdir = os.path.join(pkgdir, "lib", "release")
        #debpkgdir = os.path.join(pkgdir, "lib", "debug")

        with self.prefix(src=relpkgdir, dst="lib"):
            self.path("libSDL*.so.*")

            self.path("libalut.so*")
            self.path("libopenal.so*")

            if self.args['discord'] == 'ON':
                self.path("libdiscord_partner_sdk.so*")

        self.strip_binaries()
################################################################

if __name__ == "__main__":
    # Report our own command line so that, in case of trouble, a developer can
    # manually rerun the same command.
    print(('%s \\\n%s' %
          (sys.executable,
           ' '.join((("'%s'" % arg) if ' ' in arg else arg) for arg in sys.argv))))
    extra_arguments = [
        dict(name='bugsplat', description="""BugSplat database to which to post crashes,
             if BugSplat crash reporting is desired""", default=''),
        dict(name='discord', description="""Indication discord social sdk libraries are needed""", default='OFF'),
        dict(name='openal', description="""Indication openal libraries are needed""", default='OFF'),
        dict(name='tracy', description="""Indication tracy profiler is enabled""", default='OFF'),
        dict(name='velopack', description="""Use Velopack installer instead of NSIS""", default='OFF'),
        ]
    try:
        main(extra=extra_arguments)
    except (ManifestError, MissingError) as err:
        sys.exit("\nviewer_manifest.py failed: "+err.msg)
    except:
        raise
