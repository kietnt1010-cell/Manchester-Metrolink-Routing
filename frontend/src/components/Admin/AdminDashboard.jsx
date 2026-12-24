import { useState, useCallback } from 'react';
import Sidebar from './Sidebar';
import StationTable from './StationTable';
import PeakHoursAdmin from './PeakHoursAdmin';
import { ToastContainer } from './Toast';
export default function AdminDashboard() {
  const [tab, setTab] = useState('stations');  
  const [toasts, setToasts] = useState([]);
  const notify = useCallback((type, message) => {
    setToasts((prev) => [...prev, { id: crypto.randomUUID(), type, message }]);
  }, []);
  const removeToast = useCallback((id) => setToasts((prev) => prev.filter((t) => t.id !== id)), []);
 
  return (
    <div className="flex h-screen overflow-hidden bg-slate-50">
      <Sidebar tab={tab} setTab={setTab} />
      <div className="flex h-screen flex-1 flex-col overflow-hidden">
        <header className="flex h-16 items-center border-b border-slate-200 bg-white px-8">
          <h1 className="text-xl font-bold text-slate-900">Manchester Metrolink Admin Dashboard</h1>
        </header>
        <main className="flex-1 overflow-y-auto p-6">
          {tab === 'stations' ? <StationTable notify={notify} /> : <PeakHoursAdmin notify={notify} />}
        </main>
      </div>
      <ToastContainer toasts={toasts} removeToast={removeToast} />
    </div>
  );
}
