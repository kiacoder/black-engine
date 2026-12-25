"""Hermetic and real Pillow portable font checks."""
import os
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
from PIL import Image, ImageDraw

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import portable_font as fonts


class PortableFontTests(unittest.TestCase):
    def test_real_regular_and_bold_draw(self):
        with patch.dict(os.environ,{},clear=True):
            for bold in (False,True):
                image=Image.new("L",(180,60),0)
                ImageDraw.Draw(image).text((4,4),"Black Engine",font=fonts.portable_font(22,bold),fill=255)
                self.assertIsNotNone(image.getbbox())

    def test_preserve_windows_first_and_bold_override(self):
        with patch.dict(os.environ,{"WINDIR":str(Path("Windows"))},clear=True),patch.object(
                fonts.ImageFont,"truetype",return_value="font") as load:
            self.assertEqual(fonts.portable_font(15,True),"font")
            self.assertEqual(Path(load.call_args.args[0]).name,"segoeuib.ttf")
        with patch.dict(os.environ,{"BLACK_ENGINE_FONT":"regular.ttf","BLACK_ENGINE_FONT_BOLD":"bold.ttf"},clear=True),patch.object(
                fonts.ImageFont,"truetype",return_value="explicit") as load:
            self.assertEqual(fonts.portable_font(15,True),"explicit")
            load.assert_called_once_with("bold.ttf",15)

    def test_invalid_override_is_not_masked(self):
        with patch.dict(os.environ,{"BLACK_ENGINE_FONT":"missing.ttf"},clear=True),patch.object(
                fonts.ImageFont,"truetype",side_effect=OSError("missing")):
            with self.assertRaisesRegex(OSError,"override"):fonts.portable_font(12)

    def test_no_system_font_has_pillow_fallback(self):
        with patch.dict(os.environ,{},clear=True),patch.object(fonts.ImageFont,"truetype",side_effect=OSError),patch.object(
                fonts.ImageFont,"load_default",return_value="fallback") as fallback:
            self.assertEqual(fonts.portable_font(18),"fallback")
            fallback.assert_called_once_with(size=18)


if __name__=="__main__":
    unittest.main()
