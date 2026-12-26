"""Desktop controller regression; hardware is never accessed."""
from array import array
from pathlib import Path
import queue
import os
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import MagicMock, patch
import tkinter as tk
import ais_pluto as modem
import ais_pluto_gui as gui

def drain(events):
    result=[]
    while not events.empty():result.append(events.get_nowait())
    return result

class ControllerTest(unittest.TestCase):
    def test_settings(self):
        s=gui.Settings()
        self.assertEqual((s.count,s.rate),(3,300))
        self.assertEqual(gui.Settings(interval=50,mmsi=2).rate,1200)
        self.assertEqual((gui.Settings(mode="tone",offset=0).count,gui.Settings(mode="tone").rate),(0,0))
        for bad in (gui.Settings(interval=10),gui.Settings(seconds=121),
                    gui.Settings(gain=-19),gui.Settings(noise=float("nan")),
                    gui.Settings(mmsi=99),gui.Settings(channel=3)):
            with self.assertRaises(ValueError):bad.validate()
        with self.assertRaises(ValueError):s.validate(tx=True)
        s.validate(tx=True,confirmed=True)

    def test_export_and_unconfirmed_tx(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(gui,"waveform",return_value=(array("f",[0.,0.]),{"ok":True})) as wave, patch.object(gui,"transmit") as tx:
            path=Path(tmp)/"test.cf32"
            events=queue.Queue()
            gui.run_job(gui.Settings(),threading.Event(),events,path=path)
            self.assertEqual(path.stat().st_size,8)
            self.assertTrue(path.with_suffix(".json").is_file())
            self.assertEqual(drain(events)[-1][0],"done")
            gui.run_job(gui.Settings(),threading.Event(),events,tx=True)
            self.assertEqual(drain(events)[-1][0],"error")
            tx.assert_not_called()
            self.assertEqual(wave.call_count,1)

    def test_cancel_before_transmission(self):
        e=threading.Event()
        events=queue.Queue()
        def wave(*args,**kwargs):
            e.set()
            return array("f"),{}
        with patch.object(gui,"waveform",side_effect=wave), patch.object(gui,"transmit") as tx:
            gui.run_job(gui.Settings(),e,events,tx=True,confirmed=True)
            tx.assert_not_called()
            self.assertEqual(drain(events)[-1][0],"done")

    def test_windows_dll_search(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory=Path(tmp).resolve()
            (directory/"libiio.dll").touch()
            handle=MagicMock()
            with patch.dict(os.environ, {"AIS_LIBIIO_DIR":str(directory),"PATH":"old"}), \
                    patch.object(modem.sys,"platform","win32"), \
                    patch.object(os,"add_dll_directory",return_value=handle,create=True) as add, \
                    patch.object(modem,"_IIO_DLL_HANDLES",{}):
                modem.configure_libiio_windows()
                modem.configure_libiio_windows()
                add.assert_called_once_with(str(directory))
                self.assertIs(modem._IIO_DLL_HANDLES[str(directory)],handle)
                self.assertEqual(os.environ["PATH"],str(directory)+os.pathsep+"old")
            with patch.dict(os.environ, {"AIS_LIBIIO_DIR":str(directory/"missing")}), \
                    patch.object(modem.sys,"platform","win32"):
                with self.assertRaises(FileNotFoundError):modem.configure_libiio_windows()

    def test_usb_detection_current_port_and_filtering(self):
        def result(uri,extra=""):
            return MagicMock(stdout=f"Available contexts:\n 0: 0456:b673 (Analog Devices Inc. PlutoSDR (ADALM-PLUTO)) [usb:{uri}]\n"+extra,
                             stderr="Unable to create Local IIO context : Function not implemented (40)",returncode=1)
        unrelated=" 1: generic USB IIO [usb:1.2.3]\n 2: PlutoSDR [ip:192.168.1.1]\n"
        with patch.object(modem.sys,"platform","linux"),patch.object(modem,"configure_libiio_windows"),patch.object(modem.shutil,"which",return_value="iio_info"), \
             patch.object(modem.subprocess,"run",side_effect=[result("2.15.5",unrelated),result("2.14.5",unrelated)]) as scan:
            self.assertEqual(modem.resolve_uri("auto"),"usb:2.15.5")
            self.assertEqual(modem.resolve_uri("auto"),"usb:2.14.5")
            self.assertEqual(modem.resolve_uri("ip:192.168.1.1"),"ip:192.168.1.1")
            self.assertEqual(scan.call_count,2)
            self.assertEqual(scan.call_args.args[0][-1],"-s")
        self.assertEqual(modem.pluto_usb_contexts(unrelated),{})
        with patch.object(modem.sys,"platform","linux"),patch.object(modem,"configure_libiio_windows"),patch.object(modem.shutil,"which",return_value="iio_info"), \
             patch.object(modem.subprocess,"run",return_value=result("2.15.5"," 1: PlutoSDR [usb:2.14.5]")):
            with self.assertRaisesRegex(RuntimeError,"несколько"):modem.resolve_uri("auto")
        with patch.object(modem.sys,"platform","linux"),patch.object(modem,"configure_libiio_windows"),patch.object(modem.shutil,"which",return_value="iio_info"), \
             patch.object(modem.subprocess,"run",return_value=MagicMock(stdout=unrelated,stderr="")):
            with self.assertRaisesRegex(RuntimeError,"не найден"):modem.resolve_uri("auto")

    def test_usb_python_fallback(self):
        iio=MagicMock()
        iio.scan_contexts.return_value={"usb:1.2.3":"Analog Devices Inc. PlutoSDR","ip:pluto.local":"PlutoSDR"}
        with patch.object(modem.sys,"platform","linux"),patch.object(modem.shutil,"which",return_value=None),patch.dict(sys.modules,{"iio":iio}):
            self.assertEqual(modem.detect_pluto_usb(),"usb:1.2.3")
            iio.scan_contexts.assert_called_once()

    def test_readback_tolerances(self):
        meta = dict(lo_hz=161875000,sample_rate=2400000)
        self.assertIn("161875001",modem.verify_readback(meta,161875001,2399999))
        for lo,fs in ((161875101,2400000),(161875000,2400241),
                      (162025000,2400000),(161875000,30720000)):
            with self.assertRaisesRegex(RuntimeError,str(fs)):
                modem.verify_readback(meta,lo,fs)

    def test_transmit_cleanup_and_cancel(self):
        # Fake IIO and numpy dependencies, test the actual transmit lifecycle.
        radio=MagicMock()
        adi=MagicMock()
        adi.Pluto.return_value=radio
        np=MagicMock()
        np.max.return_value=0
        meta=dict(lo_hz=161875000,sample_rate=2400000,packets_per_minute=300)
        stop=threading.Event()
        with patch.dict(sys.modules,{"adi":adi,"numpy":np}):
            modem.transmit(array("f",[0.,0.]),meta,"ip:test",-60,120,stop=stop,on_active=stop.set)
            radio.tx.assert_called_once()
            self.assertEqual(radio.tx_hardwaregain_chan0,-89.75)
            radio.tx_destroy_buffer.assert_called_once()
            radio.reset_mock()
            stop.clear()
            radio.tx.side_effect=RuntimeError("DMA error")
            with self.assertRaises(RuntimeError):
                modem.transmit(array("f",[0.,0.]),meta,"ip:test",-60,1,stop=stop)
            self.assertEqual(radio.tx_hardwaregain_chan0,-89.75)
            radio.tx_destroy_buffer.assert_called_once()

    def test_auto_transmit_uses_current_usb_and_refuses_missing(self):
        radio=MagicMock()
        adi=MagicMock();adi.Pluto.return_value=radio
        np=MagicMock();np.max.return_value=0
        meta=dict(lo_hz=161875000,sample_rate=2400000,packets_per_minute=300)
        found=[]
        with patch.dict(sys.modules,{"adi":adi,"numpy":np}), \
             patch.object(modem,"detect_pluto_usb",side_effect=["usb:2.15.5","usb:2.14.5",RuntimeError("USB missing")]):
            for uri in ("usb:2.15.5","usb:2.14.5"):
                stop=threading.Event()
                modem.transmit(array("f",[0.,0.]),meta,"auto",-60,1,stop=stop,on_active=stop.set,on_uri=found.append)
                adi.Pluto.assert_called_with(uri=uri)
            with self.assertRaisesRegex(RuntimeError,"USB missing"):
                modem.transmit(array("f",[0.,0.]),meta,"auto",-60,1)
        self.assertEqual(found,["usb:2.15.5","usb:2.14.5"])
        self.assertEqual(adi.Pluto.call_count,2)

class WindowTest(unittest.TestCase):
    def test_window(self):
        root=tk.Tk()
        try:
            with patch.object(gui,"detect_pluto_usb",return_value="usb:2.14.5"):
                p=gui.Panel(root)
                deadline=time.monotonic()+1
                while p.detecting and time.monotonic()<deadline:
                    root.update();time.sleep(.02)
            self.assertEqual(p.usb_status.get(),"USB: usb:2.14.5")
            root.update()
            self.assertTrue(p.start_button.instate(["disabled"]))
            self.assertEqual(p.settings().uri,"auto")
            uri=p.field_widgets["uri"]
            root.clipboard_clear()
            root.clipboard_append("usb:9.8.7")
            uri.selection_range(0,"end")
            p.edit_menus["uri"].invoke(2) # Paste via right-click menu.
            self.assertEqual(p.settings().uri,"usb:9.8.7")
            p.edit_menus["uri"].invoke(3) # Select all.
            p.edit_menus["uri"].invoke(1) # Copy.
            self.assertEqual(root.clipboard_get(),"usb:9.8.7")
            # Simulate a Cyrillic physical Ctrl+V on Windows.
            if root.tk.call("tk","windowingsystem")=="win32":
                from types import SimpleNamespace
                root.clipboard_clear()
                root.clipboard_append("usb:2.15.5")
                uri.selection_range(0,"end")
                self.assertEqual(p.edit_shortcut(uri,SimpleNamespace(keysym="Cyrillic_em",keycode=86)),"break")
                self.assertEqual(p.settings().uri,"usb:2.15.5")
            with patch.object(gui,"detect_pluto_usb",return_value="usb:2.16.5"):
                p.detect_button.invoke()
                deadline=time.monotonic()+1
                while p.detecting and time.monotonic()<deadline:
                    root.update();time.sleep(.02)
            self.assertEqual(p.settings().uri,"auto")
            self.assertEqual(p.usb_status.get(),"USB: usb:2.16.5")
            self.assertEqual(len(p.table.get_children()),3)
            p.fields["mode"].set(gui.MODE_LABELS["tone"])
            self.assertEqual(p.settings().mode,"tone")
            self.assertEqual(p.total.get(),"—")
            self.assertEqual(len(p.table.get_children()),0)
            self.assertTrue(p.field_widgets["interval"].instate(["disabled"]))
            p.fields["offset"].set(gui.IF_LABELS[0])
            self.assertEqual(p.settings().offset,0)
            p.fields["mode"].set(gui.MODE_LABELS["ais"])
            self.assertTrue(p.field_widgets["interval"].instate(["!disabled"]))
            self.assertEqual(len(p.table.get_children()),3)
            p.fields["interval"].set("50")
            self.assertEqual(p.total.get(),"1200")
            p.fields["mmsi"].set("000000003")
            self.assertEqual(p.per_target.get(),"1200")
            p.confirm.set(True)
            self.assertTrue(p.start_button.instate(["!disabled"]))
            p.fields["interval"].set("bad")
            self.assertTrue(p.start_button.instate(["disabled"]))
            p.fields["interval"].set("200")
            # Actual Tk lifecycle with a fake job; no RF or network.
            def worker(settings,stop,events,**kwargs):
                events.put(("active",time.monotonic()))
                stop.wait(2)
                events.put(("done","Остановлено."))
            with patch.object(gui,"run_job",side_effect=worker):
                p.start()
                root.update()
                self.assertTrue(p.start_button.instate(["disabled"]))
                p.stop()
                deadline=time.monotonic()+3
                while p.worker and time.monotonic()<deadline:
                    root.update()
                    time.sleep(.02)
                self.assertIsNone(p.worker)
                self.assertFalse(p.confirm.get())
                self.assertTrue(p.start_button.instate(["disabled"]))
            width,height=root.minsize()
            root.geometry(f"{width}x{height}")
            root.update()
            # Buttons and table must be contained within the window.
            for widget in (p.table,p.log,p.export,p.stop_button,p.start_button):
                self.assertGreater(widget.winfo_width(),20)
                self.assertGreater(widget.winfo_height(),20)
                self.assertLessEqual(widget.winfo_rootx()+widget.winfo_width(),root.winfo_rootx()+root.winfo_width())
                self.assertLessEqual(widget.winfo_rooty()+widget.winfo_height(),root.winfo_rooty()+root.winfo_height())
        finally:root.destroy()

if __name__=="__main__":
    window="--window" in sys.argv
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(ControllerTest)
    if window:suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(WindowTest))
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    sys.exit(not result.wasSuccessful())
